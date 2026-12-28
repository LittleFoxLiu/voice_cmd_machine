#include "commands/wake_command.h"
#include "voice/voice_model.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>
#include <new>
#include <string.h>
#include <Chirale_TensorFlowLite.h>
#include <tensorflow/lite/micro/micro_interpreter.h>
#include <tensorflow/lite/micro/micro_mutable_op_resolver.h>
#include <tensorflow/lite/schema/schema_generated.h>

#include "control/commands.h"
#include "diagnostics/error_manager.h"
#include "output/log.h"
#include "voice/recording.h"
#include "voice/generated/voice_model_data.h"
#include "voice/voice_features.h"
#include "voice/voice_feature_cache.h"
#include "voice/voice_window.h"
#include "voice/voice_model_config.h"
#include "voice/voice_model_validation.h"

namespace {
namespace Data = VoiceModelData;
namespace Config = VoiceModelConfig;
namespace Features = VoiceFeatures;
constexpr size_t MAX_LABELS = 0x20;
constexpr size_t MAX_MODEL_BYTES = 300 * 1024;
static_assert(Config::INFERENCE_STEP_SAMPLES > 0 &&
              Config::INFERENCE_STEP_SAMPLES % Features::FRAME_STEP == 0,
              "Inference cadence must align with the feature hop.");

// The export provides a budget ceiling. The interpreter and allocator must
// agree on the actual size, which is also reported by voicestatus.
size_t arenaBytes = 0;
bool initialized = false;
bool attempted = false;
// Only the main loop owns the rolling window. The worker keeps its snapshot.
constexpr size_t RING_BYTES = Features::ALIGNED_RING_SAMPLES * sizeof(int16_t);
constexpr unsigned long RING_RETRY_MS = 0x03E8;
int16_t *ring = nullptr;
bool ringRetryPending = false;
unsigned long lastRingAttempt = 0;
bool testActive = false, testQueued = false;
uint8_t *arena = nullptr;
int16_t *snapshot = nullptr;
float *features = nullptr;
Features::WindowFeatureCache *extractor = nullptr;
tflite::MicroInterpreter *interpreter = nullptr;
tflite::MicroMutableOpResolver<6> resolver;
TfLiteTensor *input = nullptr;
TfLiteTensor *output = nullptr;
alignas(tflite::MicroInterpreter) uint8_t interpreterStorage[sizeof(tflite::MicroInterpreter)];
TaskHandle_t worker = nullptr;
portMUX_TYPE resultLock = portMUX_INITIALIZER_UNLOCKED;
bool jobBusy = false;
bool workerStarted = false;
uint32_t queuedAt = 0, workerStartedAt = 0;
uint32_t captureEpoch = 0, jobEpoch = 0, resultEpoch = 0;
bool resultReady = false, resultOk = false;
unsigned long resultAt = 0, jobAt = 0;
uint32_t audioSamples = 0, jobSamples = 0, resultSamples = 0, resultComputedFrames = 0;
VoicePrediction result = {};
Features::AlignedPcmWindow audioWindow;
uint64_t scheduledEnd = 0, jobWindowStart = 0;
unsigned long lastLogAt = 0;

bool matchesFeatureContract() {
  return Data::sample_rate == Features::SAMPLE_RATE &&
         Data::sample_count == Features::SAMPLE_COUNT &&
         Data::frame_length == Features::FRAME_LENGTH &&
         Data::fft_size == Features::FFT_SIZE && Data::frame_step == Features::FRAME_STEP &&
         Data::mel_bins == Features::MEL_BINS && Data::lower_hz == Features::LOWER_HZ &&
         Data::upper_hz == Features::UPPER_HZ && Data::log_floor == Features::LOG_FLOOR;
}

void releaseMemory() {
  if (interpreter != nullptr) {
    interpreter->~MicroInterpreter();
    interpreter = nullptr;
  }
  delete extractor; extractor = nullptr;
  delete[] features; features = nullptr;
  heap_caps_free(snapshot); snapshot = nullptr;
  heap_caps_free(ring); ring = nullptr;
  heap_caps_free(arena); arena = nullptr; arenaBytes = 0;
}

bool failInitialization(const char *message, ErrorCode code = ErrorCode::ModelInit, int driver = 0) {
  REPORT_ERROR(code, driver);
  Serial.printf("Voice: %s; existing commands, recording and quiet monitoring remain available.\n", message);
  releaseMemory();
  return false;
}

void resetCapture() {
  audioWindow.reset(ring);
  scheduledEnd = 0;
  WakeCommand::reset();
  portENTER_CRITICAL(&resultLock);
  ++captureEpoch;
  resultReady = false;
  portEXIT_CRITICAL(&resultLock);
}

bool allocateRing() {
  ring = static_cast<int16_t *>(heap_caps_malloc(RING_BYTES, MALLOC_CAP_8BIT));
  return ring != nullptr;
}

bool resumeCapture() {
  if (ring) return true;
  if (recording_is_busy()) return false;
  const unsigned long now = millis();
  if (ringRetryPending && now - lastRingAttempt < RING_RETRY_MS) return false;
  if (!allocateRing()) {
    lastRingAttempt = now;
    REPORT_ERROR(ErrorCode::RingAllocation, 0, RING_BYTES, ESP.getFreeHeap());
    ringRetryPending = true;
    return false;
  }
  ringRetryPending = false;
  resetCapture();
  return true;
}

bool queueWindowInference(const Features::WindowPosition &position) {
  bool schedule = false;
  portENTER_CRITICAL(&resultLock);
  // Preserve the result mailbox until the main loop has consumed it.
  if (!jobBusy && !resultReady) {
    jobBusy = true; jobEpoch = captureEpoch;
    workerStarted = false;
    queuedAt = millis();
    jobAt = queuedAt - static_cast<unsigned long>(position.lag * 0x03E8 / Features::SAMPLE_RATE);
    jobSamples = audioSamples - static_cast<uint32_t>(position.lag);
    jobWindowStart = position.start;
    schedule = true;
  }
  portEXIT_CRITICAL(&resultLock);
  if (!schedule) return false;
  // The worker reads only its own snapshot, even if recording starts mid-job.
  if (!audioWindow.copyLatest(snapshot, Features::SAMPLE_COUNT)) {
    portENTER_CRITICAL(&resultLock);
    jobBusy = false;
    portEXIT_CRITICAL(&resultLock);
    REPORT_ERROR(ErrorCode::Snapshot);
    return false;
  }
  scheduledEnd = position.end;
  xTaskNotifyGive(worker);
  return true;
}

// This task never dispatches commands or writes application serial messages.
// The main Arduino loop keeps draining I2S while inference runs on the C3.
void inferenceWorker(void *) {
  uint32_t cacheEpoch = UINT32_MAX;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const uint32_t startedAt = millis();
    portENTER_CRITICAL(&resultLock);
    workerStartedAt = startedAt;
    workerStarted = true;
    portEXIT_CRITICAL(&resultLock);
    VoicePrediction prediction = {};
    const int64_t started = esp_timer_get_time();
    if (cacheEpoch != jobEpoch) {
      extractor->reset();
      cacheEpoch = jobEpoch;
    }
    bool ok = extractor->extract(snapshot, Features::SAMPLE_COUNT, jobWindowStart,
                                 features, Features::FEATURE_COUNT);
    prediction.feature_us = static_cast<uint32_t>(esp_timer_get_time() - started);
    if (!ok) REPORT_ERROR(ErrorCode::Features);
    if (ok) {
      for (size_t i = 0; i < Features::FEATURE_COUNT; ++i) {
        long value = lroundf(features[i] / input->params.scale) + input->params.zero_point;
        if (value < -128) value = -128;
        if (value > 127) value = 127;
        input->data.int8[i] = static_cast<int8_t>(value);
      }
      const int64_t inferenceStarted = esp_timer_get_time();
      const auto invoked = interpreter->Invoke();
      ok = invoked == kTfLiteOk;
      prediction.inference_us = static_cast<uint32_t>(esp_timer_get_time() - inferenceStarted);
      if (!ok) REPORT_ERROR(ErrorCode::Inference, invoked);
    }
    if (ok) {
      size_t best = 0;
      float bestScore = -1.0f, secondScore = -1.0f;
      for (size_t i = 0; i < Data::label_count; ++i) {
        const float score = (static_cast<int>(output->data.int8[i]) - output->params.zero_point) * output->params.scale;
        if (score > bestScore) {
          secondScore = bestScore; bestScore = score; best = i;
        } else if (score > secondScore) secondScore = score;
      }
      prediction.label = Data::labels[best];
      prediction.command = Data::commands[best];
      prediction.confidence = bestScore;
      prediction.margin = bestScore - secondScore;
    }
    portENTER_CRITICAL(&resultLock);
    result = prediction;
    resultEpoch = jobEpoch;
    resultOk = ok;
    resultAt = jobAt;
    resultSamples = jobSamples;
    resultComputedFrames = static_cast<uint32_t>(extractor->computedFrames());
    resultReady = true;
    jobBusy = false;
    portEXIT_CRITICAL(&resultLock);
    // Yield even with an unusually slow model; queued windows are never stacked.
    vTaskDelay(1);
  }
}
}  // namespace

bool voice_model_init() {
  if (attempted) return initialized;
  attempted = true;
  if (Data::model_size == 0) {
    queueSerialText("Voice: no trained model installed; recording and quiet monitoring are ready.\r\n");
    return false;
  }
  if (Data::model_size > MAX_MODEL_BYTES || Data::label_count < 2 ||
      Data::label_count > MAX_LABELS || !matchesFeatureContract() ||
      !isfinite(Data::confidence_threshold) || Data::confidence_threshold <= 0 ||
      Data::confidence_threshold > 1) {
    return failInitialization("model metadata or feature configuration does not match firmware");
  }
  if (!Data::is_production) {
    return failInitialization("non-production model is not supported");
  }
  for (size_t i = 0; i < Data::label_count; ++i) {
    if (Data::labels[i] == nullptr || Data::labels[i][0] == '\0')
      return failInitialization("model has an empty label");
    if (Data::commands[i] != nullptr && strcmp(Data::commands[i], "voice") != 0)
      return failInitialization("voice command mappings must use the OLED-only voice handler");
    // Reject categories can never cause hardware actions, regardless of metadata.
    if ((!strcmp(Data::labels[i], "unknown") || !strcmp(Data::labels[i], "silence") ||
         !strcmp(Data::labels[i], "noise")) && Data::commands[i] != nullptr)
      return failInitialization("reject labels must have no command mapping");
  }
  flatbuffers::Verifier verifier(Data::model, Data::model_size);
  if (!tflite::VerifyModelBuffer(verifier)) return failInitialization("invalid TFLite FlatBuffer");
  const tflite::Model *model = tflite::GetModel(Data::model);
  if (model->version() != TFLITE_SCHEMA_VERSION)
    return failInitialization("unsupported TFLite schema version");
  if (!VoiceModelValidation::supportsDenseQuantization(model))
    return failInitialization("unsupported Dense quantization; re-export with current voice_recog tools");
  if (Data::tensor_arena_bytes < 0x1000 || Data::tensor_arena_bytes > Config::MAX_TENSOR_ARENA_BYTES)
    return failInitialization("tensor arena exceeds configured memory budget");

  arenaBytes = Data::tensor_arena_bytes < Config::RUNTIME_ARENA_BYTES
                   ? Data::tensor_arena_bytes : Config::RUNTIME_ARENA_BYTES;
  const uint32_t heapBefore = ESP.getFreeHeap();
  arena = static_cast<uint8_t *>(heap_caps_aligned_alloc(16, arenaBytes, MALLOC_CAP_8BIT));
  if (!arena || !allocateRing())
    return failInitialization("not enough contiguous RAM for model and audio window", ErrorCode::ModelAllocation);
  snapshot = static_cast<int16_t *>(heap_caps_malloc(Features::SAMPLE_COUNT * sizeof(int16_t), MALLOC_CAP_8BIT));
  extractor = new (std::nothrow) Features::WindowFeatureCache();
  features = new (std::nothrow) float[Features::FEATURE_COUNT];
  if (!snapshot || !extractor || !features)
    return failInitialization("not enough contiguous RAM for inference buffers", ErrorCode::ModelAllocation);
  if (resolver.AddConv2D() != kTfLiteOk || resolver.AddDepthwiseConv2D() != kTfLiteOk ||
      resolver.AddAveragePool2D() != kTfLiteOk || resolver.AddFullyConnected() != kTfLiteOk ||
      resolver.AddReshape() != kTfLiteOk || resolver.AddSoftmax() != kTfLiteOk)
    return failInitialization("could not register model operators");
  interpreter = new (interpreterStorage) tflite::MicroInterpreter(model, resolver, arena, arenaBytes);
  const auto allocation = interpreter->AllocateTensors();
  if (allocation != kTfLiteOk)
    return failInitialization("TFLM tensor allocation failed", ErrorCode::ModelAllocation, allocation);
  if (interpreter->inputs_size() != 1 || interpreter->outputs_size() != 1)
    return failInitialization("expected exactly one input and one output tensor");
  input = interpreter->input(0); output = interpreter->output(0);
  if (!input || !output || input->type != kTfLiteInt8 || output->type != kTfLiteInt8 ||
      input->dims->size != 4 || input->dims->data[0] != 1 ||
      input->dims->data[1] != static_cast<int>(Features::FRAME_COUNT) ||
      input->dims->data[2] != static_cast<int>(Features::MEL_BINS) || input->dims->data[3] != 1 ||
      input->bytes != Features::FEATURE_COUNT || output->dims->size != 2 ||
      output->dims->data[0] != 1 || output->dims->data[1] != static_cast<int>(Data::label_count) ||
      output->bytes != Data::label_count || !isfinite(input->params.scale) ||
      !isfinite(output->params.scale) || input->params.scale <= 0 || output->params.scale <= 0)
    return failInitialization("model tensor shapes or int8 quantization do not match");
  const auto created = xTaskCreate(inferenceWorker, "voice_infer", Config::WORKER_STACK_BYTES,
                                   nullptr, tskIDLE_PRIORITY + 1, &worker);
  if (created != pdPASS)
    return failInitialization("could not start the inference worker", ErrorCode::ModelWorker, created);
  audioWindow.reset(ring);
  initialized = true;
  queueSerialFormat("Voice: %u labels, model %u bytes, arena %u/%u bytes, heap %u -> %u, largest block %u.\n",
                Data::label_count, Data::model_size, static_cast<unsigned>(interpreter->arena_used_bytes()),
                static_cast<unsigned>(arenaBytes),
                static_cast<unsigned>(heapBefore), static_cast<unsigned>(ESP.getFreeHeap()),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  return true;
}

void voice_model_process_audio(const int16_t *samples, size_t count) {
  if (!initialized) return;
  if (recording_is_busy()) {
    voice_model_pause_for_recording();
    return;
  }
  if (!samples || count == 0 || !resumeCapture()) return;
  audioSamples += static_cast<uint32_t>(count);
  if (!audioWindow.append(samples, count)) return;
  if (testActive) return;  // The controller supplies exactly one test clip.
  Features::WindowPosition position;
  if (!audioWindow.position(&position) ||
      (scheduledEnd != 0 && position.end - scheduledEnd < Config::INFERENCE_STEP_SAMPLES)) return;
  queueWindowInference(position);
}

void voice_model_poll() {
  if (!initialized || testActive) return;
  if (recording_is_busy()) { voice_model_pause_for_recording(); return; }
  VoicePrediction prediction = {};
  bool ready = false, ok = false;
  uint32_t epoch = 0;
  unsigned long at = 0;
  uint32_t sampleEnd = 0, computedFrames = 0;
  portENTER_CRITICAL(&resultLock);
  if (resultReady) {
    prediction = result;
    ready = true;
    ok = resultOk;
    epoch = resultEpoch;
    at = resultAt;
    sampleEnd = resultSamples;
    computedFrames = resultComputedFrames;
    resultReady = false;
  }
  portEXIT_CRITICAL(&resultLock);
  const unsigned long now = millis();
  if (!ready || epoch != captureEpoch) return;
  // The mailbox is consumed here and may be empty at the next monitor tick.
  const uint32_t ageMs = now - at;
  if (ageMs >= Diagnostics::Config::PREDICTION_MS)
    REPORT_ERROR(ErrorCode::PredictionOld, 0, ageMs, Diagnostics::Config::PREDICTION_MS);
  if (Config::RESULT_MAX_AGE_MS > 0 && now - at > Config::RESULT_MAX_AGE_MS) {
    WakeCommand::resetAcceptance();
    if (now - lastLogAt >= Config::LOG_INTERVAL_MS) {
      queueSerialFormat(SerialTextKind::Diagnostic,
                        "Voice: discarded stale inference (%lu ms since the audio window).\n", now - at);
      lastLogAt = now;
    }
    return;
  }
  if (!ok) {
    WakeCommand::clearConfirmation();
    // The worker recorded the specific failure before publishing this result.
    return;
  }
  int index = -1;
  for (size_t i = 0; i < Data::label_count; ++i)
    if (prediction.label == Data::labels[i]) { index = static_cast<int>(i); break; }
  const WakeCommand::Result routed = WakeCommand::process(
      prediction, index, Data::is_production, static_cast<uint32_t>(now));
  if (!routed.logDecision) return;
  const VoiceRecognition::Decision &decision = routed.decision;
  const bool hasCommand = routed.hasCommand;

  // Avoid formatting trace rows and looking up the log handler in normal operation.
  if (serialTraceFocused()) {
    char information[0xC0];
    const int length = snprintf(information, sizeof(information),
        "VLOG,%lu,%s,%.6f,%.6f,%u,%s,%lu,%lu,%lu,%lu,%lu,%lu,%u,%lu",
        static_cast<unsigned long>(now), prediction.label, prediction.confidence, prediction.margin,
        static_cast<unsigned>(decision.confirmations), decision.reason, static_cast<unsigned long>(sampleEnd), now - at,
        static_cast<unsigned long>(prediction.feature_us), static_cast<unsigned long>(prediction.inference_us),
        static_cast<unsigned long>(computedFrames), static_cast<unsigned long>(decision.blockRemainingMs),
        decision.duplicate ? 1u : 0u,
        static_cast<unsigned long>(captureEpoch));
    if (length > 0 && static_cast<size_t>(length) < sizeof(information)) executeCommand("log", information);
  } else if (hasCommand && (decision.accepted || now - lastLogAt >= Config::LOG_INTERVAL_MS)) {
    queueSerialFormat("Voice: %s %.3f (margin %.3f), features %lu us, inference %lu us, %s.\n",
                      prediction.label, prediction.confidence, prediction.margin,
                      static_cast<unsigned long>(prediction.feature_us),
                      static_cast<unsigned long>(prediction.inference_us),
                      decision.accepted ? "command executed" : "no command executed");
    lastLogAt = now;
  }
}

VoiceModelStatus voice_model_status() {
  portENTER_CRITICAL(&resultLock);
  const VoiceModelStatus status = {initialized, testActive || !ring, jobBusy,
                                   workerStarted, queuedAt, workerStartedAt};
  portEXIT_CRITICAL(&resultLock);
  return status;
}

bool voice_model_is_enabled() { return initialized && Data::is_production; }

void voice_model_pause_for_recording() {
  if (!initialized || !recording_is_busy()) return;
  ringRetryPending = false;
  if (!ring) return;
  // Detach before freeing. A running inference reads only its own snapshot,
  // and resetCapture invalidates its pending result.
  int16_t *previous = ring;
  ring = nullptr;
  resetCapture();
  heap_caps_free(previous);
}

void voice_model_reset_audio() {
  if (!initialized) return;
  resetCapture();
}

bool voice_model_begin_test() {
  if (!initialized || testActive || recording_is_busy()) return false;
  // A test can arrive before the first live samples after recording.
  if (!ring) {
    if (!resumeCapture()) return false;
  } else {
    resetCapture();
  }
  testActive = true;
  testQueued = false;
  return true;
}

VoiceModelTestStatus voice_model_poll_test(VoicePrediction *prediction) {
  if (!initialized || !testActive || prediction == nullptr || recording_is_busy())
    return VoiceModelTestStatus::Failed;
  if (!testQueued) {
    Features::WindowPosition position;
    if (!audioWindow.position(&position) || position.start != 0 ||
        position.end != Features::SAMPLE_COUNT) return VoiceModelTestStatus::Failed;
    // Drain an old live result only after its worker has released the snapshot.
    portENTER_CRITICAL(&resultLock);
    if (!jobBusy) resultReady = false;
    portEXIT_CRITICAL(&resultLock);
    testQueued = queueWindowInference(position);
    return VoiceModelTestStatus::Pending;
  }
  bool ready = false, ok = false;
  uint32_t epoch = 0;
  portENTER_CRITICAL(&resultLock);
  if (resultReady) {
    *prediction = result;
    ok = resultOk;
    epoch = resultEpoch;
    resultReady = false;
    ready = true;
  }
  portEXIT_CRITICAL(&resultLock);
  if (!ready) return VoiceModelTestStatus::Pending;
  if (!ok || epoch != captureEpoch || !prediction->label || !prediction->label[0])
    return VoiceModelTestStatus::Failed;
  return VoiceModelTestStatus::Ready;
}

void voice_model_end_test() {
  if (!initialized || !testActive) return;
  testActive = testQueued = false;
  resetCapture();
}

void voice_model_report_status() {
  queueSerialFormat(SerialTextKind::Diagnostic,
                    "VOICE_STATUS initialized=%u production=%u model_bytes=%u arena_budget=%lu arena_used=%lu step_samples=%lu max_age_ms=%lu mel_bins=%u feature_count=%u fft_fixed=%u cpu_mhz=%lu heap=%lu largest=%lu\n",
                initialized ? 1u : 0u, Data::is_production ? 1u : 0u, Data::model_size,
                static_cast<unsigned long>(arenaBytes),
                static_cast<unsigned long>(interpreter ? interpreter->arena_used_bytes() : 0),
                static_cast<unsigned long>(Config::INFERENCE_STEP_SAMPLES), Config::RESULT_MAX_AGE_MS,
                static_cast<unsigned>(Features::MEL_BINS), static_cast<unsigned>(Features::FEATURE_COUNT),
                static_cast<unsigned>(VoiceFeatures::USES_INTEGER_FFT),
                static_cast<unsigned long>(getCpuFrequencyMhz()),
                static_cast<unsigned long>(ESP.getFreeHeap()),
                static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
}
