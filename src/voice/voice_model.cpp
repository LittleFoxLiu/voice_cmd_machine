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
// Retain one hop beyond the model window so grid alignment never reads samples
// already overwritten by the newest capture chunk.
constexpr size_t RING_SAMPLE_COUNT = Features::ALIGNED_RING_SAMPLES;
static_assert(Config::INFERENCE_STEP_SAMPLES > 0 &&
              Config::INFERENCE_STEP_SAMPLES % Features::FRAME_STEP == 0,
              "Inference cadence must align with the feature hop.");

bool initialized = false;
bool attempted = false;
VoiceModelValidation::GoldenResult goldenStatus;
VoiceModelValidation::GoldenResult frontendStatus;
bool paused = false;
bool testActive = false, testQueued = false;
uint8_t *arena = nullptr;
int16_t *ring = nullptr;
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
uint32_t captureEpoch = 0, jobEpoch = 0, resultEpoch = 0;
bool resultReady = false, resultOk = false;
unsigned long resultAt = 0, jobAt = 0;
uint32_t audioSamples = 0, jobSamples = 0, resultSamples = 0, resultComputedFrames = 0;
VoicePrediction result = {};
VoicePrediction publicPrediction = {};
bool publicReady = false;
Features::AlignedPcmWindow audioWindow;
uint64_t scheduledEnd = 0, jobWindowStart = 0;
int candidate = -1, lastDispatched = -1;
uint8_t confirmations = 0;
bool hasDispatched = false;
unsigned long lastCommandAt = 0, lastLogAt = 0;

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
  heap_caps_free(arena); arena = nullptr;
}

bool failInitialization(const char *message) {
  Serial.printf("Voice: %s; existing commands, recording and quiet monitoring remain available.\n", message);
  releaseMemory();
  return false;
}

void resetCapture() {
  audioWindow.reset(ring);
  scheduledEnd = 0;
  candidate = lastDispatched = -1;
  confirmations = 0;
  publicReady = false;
  portENTER_CRITICAL(&resultLock);
  ++captureEpoch;
  resultReady = false;
  portEXIT_CRITICAL(&resultLock);
}

bool queueWindowInference(const Features::WindowPosition &position) {
  bool schedule = false;
  portENTER_CRITICAL(&resultLock);
  // Preserve the result mailbox until the main loop has consumed it.
  if (!jobBusy && !resultReady) {
    jobBusy = true; jobEpoch = captureEpoch;
    jobAt = millis() - static_cast<unsigned long>(position.lag * 0x03E8 / Features::SAMPLE_RATE);
    jobSamples = audioSamples - static_cast<uint32_t>(position.lag);
    jobWindowStart = position.start;
    schedule = true;
  }
  portEXIT_CRITICAL(&resultLock);
  if (!schedule) return false;
  // Only this loop writes ring; the worker reads a stable separate snapshot.
  if (!audioWindow.copyLatest(snapshot, Features::SAMPLE_COUNT)) {
    portENTER_CRITICAL(&resultLock);
    jobBusy = false;
    portEXIT_CRITICAL(&resultLock);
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
    VoicePrediction prediction = {};
    const int64_t started = esp_timer_get_time();
    if (cacheEpoch != jobEpoch) {
      extractor->reset();
      cacheEpoch = jobEpoch;
    }
    bool ok = extractor->extract(snapshot, Features::SAMPLE_COUNT, jobWindowStart,
                                 features, Features::FEATURE_COUNT);
    prediction.feature_us = static_cast<uint32_t>(esp_timer_get_time() - started);
    if (ok) {
      for (size_t i = 0; i < Features::FEATURE_COUNT; ++i) {
        long value = lroundf(features[i] / input->params.scale) + input->params.zero_point;
        if (value < -128) value = -128;
        if (value > 127) value = 127;
        input->data.int8[i] = static_cast<int8_t>(value);
      }
      const int64_t inferenceStarted = esp_timer_get_time();
      ok = interpreter->Invoke() == kTfLiteOk;
      prediction.inference_us = static_cast<uint32_t>(esp_timer_get_time() - inferenceStarted);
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
      prediction.is_production = Data::is_production;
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
    Serial.println("Voice: no trained model installed; recording and quiet monitoring are ready.");
    return false;
  }
  if (Data::model_size > MAX_MODEL_BYTES || Data::label_count < 2 ||
      Data::label_count > MAX_LABELS || !matchesFeatureContract() ||
      !isfinite(Data::confidence_threshold) || Data::confidence_threshold <= 0 ||
      Data::confidence_threshold > 1) {
    return failInitialization("model metadata or feature configuration does not match firmware");
  }
  if (!Data::is_production && !VOICE_MODEL_ALLOW_SMOKE) {
    return failInitialization("synthetic smoke model is disabled (diagnostic build required)");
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

  const uint32_t heapBefore = ESP.getFreeHeap();
  arena = static_cast<uint8_t *>(heap_caps_aligned_alloc(16, Data::tensor_arena_bytes, MALLOC_CAP_8BIT));
  ring = static_cast<int16_t *>(heap_caps_malloc(RING_SAMPLE_COUNT * sizeof(int16_t), MALLOC_CAP_8BIT));
  snapshot = static_cast<int16_t *>(heap_caps_malloc(Features::SAMPLE_COUNT * sizeof(int16_t), MALLOC_CAP_8BIT));
  extractor = new (std::nothrow) Features::WindowFeatureCache();
  features = new (std::nothrow) float[Features::FEATURE_COUNT];
  if (!arena || !ring || !snapshot || !extractor || !features)
    return failInitialization("not enough contiguous RAM for inference buffers");
  if (resolver.AddConv2D() != kTfLiteOk || resolver.AddDepthwiseConv2D() != kTfLiteOk ||
      resolver.AddAveragePool2D() != kTfLiteOk || resolver.AddFullyConnected() != kTfLiteOk ||
      resolver.AddReshape() != kTfLiteOk || resolver.AddSoftmax() != kTfLiteOk)
    return failInitialization("could not register model operators");
  interpreter = new (interpreterStorage) tflite::MicroInterpreter(model, resolver, arena, Data::tensor_arena_bytes);
  if (interpreter->AllocateTensors() != kTfLiteOk)
    return failInitialization("TFLM tensor allocation failed");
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
  goldenStatus = VoiceModelValidation::verifyGolden(*interpreter, Data::sha256);
  if (goldenStatus.checked && !goldenStatus.passed)
    return failInitialization(goldenStatus.reason ? goldenStatus.reason : "golden verification failed");
  frontendStatus = VoiceModelValidation::verifyFrontend(*extractor, features);
  if (frontendStatus.checked && !frontendStatus.passed)
    return failInitialization(frontendStatus.reason ? frontendStatus.reason : "frontend verification failed");
  if (xTaskCreate(inferenceWorker, "voice_infer", Config::WORKER_STACK_BYTES,
                  nullptr, tskIDLE_PRIORITY + 1, &worker) != pdPASS)
    return failInitialization("could not start the inference worker");
  audioWindow.reset(ring);
  initialized = true;
  Serial.printf("Voice: %u labels, model %u bytes, arena %u/%u bytes, heap %u -> %u, largest block %u.\n",
                Data::label_count, Data::model_size, static_cast<unsigned>(interpreter->arena_used_bytes()),
                static_cast<unsigned>(Data::tensor_arena_bytes),
                static_cast<unsigned>(heapBefore), static_cast<unsigned>(ESP.getFreeHeap()),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
  if (!Data::is_production) Serial.println("Voice: synthetic diagnostic model; hardware command dispatch is disabled.");
  return true;
}

void voice_model_process_audio(const int16_t *samples, size_t count) {
  if (!initialized) return;
  if (recording_is_busy()) {
    voice_model_pause_for_recording();
    return;
  }
  if (paused) { resetCapture(); paused = false; }
  if (!samples || count == 0) return;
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
    prediction = result; ready = true; ok = resultOk; epoch = resultEpoch; at = resultAt; sampleEnd = resultSamples; computedFrames = resultComputedFrames;
    resultReady = false;
  }
  portEXIT_CRITICAL(&resultLock);
  const unsigned long now = millis();
  if (!ready || epoch != captureEpoch) return;
  if (VOICE_BENCHMARK) {
    Serial.printf("BENCH sample_end=%lu age_ms=%lu feature_us=%lu inference_us=%lu ok=%u heap=%lu largest=%lu cache_frames=%lu\n",
                  static_cast<unsigned long>(sampleEnd), now - at,
                  static_cast<unsigned long>(prediction.feature_us),
                  static_cast<unsigned long>(prediction.inference_us), ok ? 1u : 0u,
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
                  static_cast<unsigned long>(computedFrames));
  }
  if (Config::RESULT_MAX_AGE_MS > 0 && now - at > Config::RESULT_MAX_AGE_MS) {
    candidate = lastDispatched = -1; confirmations = 0;
    if (now - lastLogAt >= Config::LOG_INTERVAL_MS) {
      Serial.printf("Voice: discarded stale inference (%lu ms since the audio window).\n", now - at);
      lastLogAt = now;
    }
    return;
  }
  if (!ok) {
    confirmations = 0; candidate = -1;
    if (now - lastLogAt >= Config::LOG_INTERVAL_MS) {
      Serial.println("Voice: feature extraction or TFLM inference failed."); lastLogAt = now;
    }
    return;
  }
  int index = -1;
  for (size_t i = 0; i < Data::label_count; ++i)
    if (prediction.label == Data::labels[i]) { index = static_cast<int>(i); break; }
  const bool confident = prediction.confidence >= Data::confidence_threshold &&
                         prediction.margin >= Config::MIN_MARGIN;
  if (confident) {
    if (candidate == index) {
      if (confirmations < Config::CONFIRMATIONS) ++confirmations;
    } else { candidate = index; confirmations = 1; }
  } else { candidate = -1; confirmations = 0; lastDispatched = -1; }
  if (!prediction.command || !prediction.command[0]) lastDispatched = -1;
  if (Data::is_production && confident && confirmations >= Config::CONFIRMATIONS &&
      prediction.command && prediction.command[0] && index != lastDispatched &&
      (!hasDispatched || now - lastCommandAt >= Config::DUPLICATE_SUPPRESSION_MS)) {
    executeCommand(prediction.command, prediction.label);
    prediction.accepted = true;
    lastDispatched = index; lastCommandAt = now; hasDispatched = true;
  }
  publicPrediction = prediction; publicReady = true;
  if (prediction.accepted || now - lastLogAt >= Config::LOG_INTERVAL_MS) {
    Serial.printf("Voice%s: %s %.3f (margin %.3f), features %lu us, inference %lu us, %s.\n",
                  Data::is_production ? "" : " diagnostic", prediction.label,
                  prediction.confidence, prediction.margin,
                  static_cast<unsigned long>(prediction.feature_us),
                  static_cast<unsigned long>(prediction.inference_us),
                  prediction.accepted ? "command executed" : "no command executed");
    lastLogAt = now;
  }
}

bool voice_model_predict(VoicePrediction *prediction) {
  if (!prediction || !publicReady) return false;
  *prediction = publicPrediction; publicReady = false; return true;
}

bool voice_model_is_enabled() { return initialized && Data::is_production; }

void voice_model_pause_for_recording() {
  if (!initialized || paused) return;
  // Incrementing the capture epoch also invalidates results from a running job.
  resetCapture();
  paused = true;
}

void voice_model_reset_audio() {
  if (!initialized) return;
  resetCapture();
  paused = recording_is_busy();
}

bool voice_model_begin_test() {
  if (!initialized || testActive || recording_is_busy()) return false;
  // A previous job may finish, but its epoch cannot match the diagnostic clip.
  resetCapture();
  paused = false;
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
  paused = recording_is_busy();
}

void voice_model_report_status() {
  Serial.printf("VOICE_STATUS initialized=%u production=%u model_bytes=%u arena_budget=%lu arena_used=%lu step_samples=%lu max_age_ms=%lu mel_bins=%u feature_count=%u fft_fixed=%u cpu_mhz=%lu heap=%lu largest=%lu golden_checked=%u golden_ok=%u golden_max_lsb=%lu golden_cases=%lu frontend_checked=%u frontend_ok=%u frontend_max_lsb=%lu\n",
                initialized ? 1u : 0u, Data::is_production ? 1u : 0u, Data::model_size,
                static_cast<unsigned long>(Data::tensor_arena_bytes),
                static_cast<unsigned long>(interpreter ? interpreter->arena_used_bytes() : 0),
                static_cast<unsigned long>(Config::INFERENCE_STEP_SAMPLES), Config::RESULT_MAX_AGE_MS,
                static_cast<unsigned>(Features::MEL_BINS), static_cast<unsigned>(Features::FEATURE_COUNT),
                static_cast<unsigned>(VOICE_FIXED_FFT),
                static_cast<unsigned long>(getCpuFrequencyMhz()),
                static_cast<unsigned long>(ESP.getFreeHeap()),
                static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
                goldenStatus.checked ? 1u : 0u, goldenStatus.passed ? 1u : 0u,
                static_cast<unsigned long>(goldenStatus.max_lsb),
                static_cast<unsigned long>(goldenStatus.cases),
                frontendStatus.checked ? 1u : 0u, frontendStatus.passed ? 1u : 0u,
                static_cast<unsigned long>(frontendStatus.max_lsb));
}