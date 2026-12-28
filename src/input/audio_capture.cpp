#include "input/audio_capture.h"
#include "diagnostics/error_manager.h"

#include <ESP_I2S.h>

namespace {
constexpr size_t READ_FRAMES = 0x0100;
constexpr uint8_t MAX_DRAIN_READS = 0x10;
constexpr int32_t PCM16_DIVISOR = 0x00010000;
struct StereoFrame { int32_t left; int32_t right; };
static_assert(sizeof(StereoFrame) == 0x08, "Unexpected I2S frame layout.");
I2SClass microphone;
StereoFrame frames[READ_FRAMES];
bool initialized = false;
bool running = false;
bool recoveryBlocked = false;
int lastError = ESP_OK;
volatile bool receiveOverflowed = false;

bool IRAM_ATTR onReceiveOverflow(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  // ISR context: only mark discontinuity; never allocate, log, or read I2S here.
  receiveOverflowed = true;
  return false;
}

bool discardOverflow() {
  if (!receiveOverflowed) return false;
  receiveOverflowed = false;
  // Discard every queued pre-gap DMA frame before accepting a fresh waveform.
  // Bounded, timeout-zero reads keep the Arduino loop responsive.
  for (uint8_t read = 0; read < MAX_DRAIN_READS; ++read) {
    size_t bytes = 0;
    const esp_err_t status = i2s_channel_read(microphone.rxChan(), frames,
                                             sizeof(frames), &bytes, 0);
    if ((status != ESP_OK && status != ESP_ERR_TIMEOUT) || bytes == 0) break;
  }
  lastError = ESP_FAIL;
  REPORT_ERROR(ErrorCode::MicrophoneOverflow, lastError);
  return true;
}
}

bool audio_capture_init() {
  if (initialized) return true;
  if (recoveryBlocked) return false;
  // INMP441 needs 64 bit clocks/frame; L/R=GND selects the left 32-bit slot.
  microphone.setPins(AudioCaptureConfig::SCK_PIN, AudioCaptureConfig::WS_PIN,
                     -1, AudioCaptureConfig::SD_PIN);
  if (!microphone.begin(I2S_MODE_STD, AudioCaptureConfig::SAMPLE_RATE_HZ,
                        I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO)) {
    lastError = microphone.lastError();
    REPORT_ERROR(ErrorCode::MicrophoneInit, lastError);
    microphone.end();
    return false;
  }
  // ESP_I2S::begin enables RX. DMA callbacks must be registered while stopped.
  esp_err_t status = i2s_channel_disable(microphone.rxChan());
  bool rxStopped = status == ESP_OK;
  if (status == ESP_OK) {
    i2s_event_callbacks_t callbacks = {};
    callbacks.on_recv_q_ovf = onReceiveOverflow;
    status = i2s_channel_register_event_callback(microphone.rxChan(), &callbacks, nullptr);
  }
  if (status == ESP_OK) {
    receiveOverflowed = false;
    status = i2s_channel_enable(microphone.rxChan());
    if (status == ESP_OK) rxStopped = false;
  }
  if (status != ESP_OK) {
    lastError = status;
    REPORT_ERROR(ErrorCode::MicrophoneInit, status);
    // I2SClass::end() first disables RX and returns early if it is already
    // stopped. Restore its expected running state before library teardown.
    if (rxStopped) {
      const esp_err_t restored = i2s_channel_enable(microphone.rxChan());
      if (restored != ESP_OK) {
        lastError = restored;
        REPORT_ERROR(ErrorCode::MicrophoneShutdown, restored);
        recoveryBlocked = true;
        Serial.println("INMP441: I2S cleanup could not restore RX; reset the board before retrying.");
        return false;
      }
    }
    if (!microphone.end()) {
      REPORT_ERROR(ErrorCode::MicrophoneShutdown, microphone.lastError());
      recoveryBlocked = true;
      Serial.println("INMP441: I2S cleanup failed; reset the board before retrying.");
    }
    return false;
  }
  lastError = ESP_OK;
  initialized = true;
  return true;
}

bool audio_capture_start() {
  running = audio_capture_init();
  return running;
}

size_t audio_capture_read(int16_t *samples, size_t capacity) {
  if (!running || samples == nullptr || capacity == 0) return 0;
  if (discardOverflow()) return 0;
  const size_t requested = capacity < READ_FRAMES ? capacity : READ_FRAMES;
  size_t bytesRead = 0;
  const esp_err_t result = i2s_channel_read(microphone.rxChan(), frames,
                                           requested * sizeof(StereoFrame), &bytesRead, 0);
  if (result != ESP_OK && result != ESP_ERR_TIMEOUT) {
    lastError = result;
    REPORT_ERROR(ErrorCode::MicrophoneRead, result);
    return 0;
  }
  if (discardOverflow()) return 0;
  if (bytesRead % sizeof(StereoFrame) != 0) {
    lastError = ESP_FAIL;
    REPORT_ERROR(ErrorCode::MicrophoneAlignment, lastError, bytesRead, sizeof(StereoFrame));
    return 0;
  }
  lastError = ESP_OK;
  const size_t count = bytesRead / sizeof(StereoFrame);
  for (size_t i = 0; i < count; ++i) {
    // The signed 24-bit microphone value is left-aligned in the 32-bit slot.
    samples[i] = static_cast<int16_t>(frames[i].left / PCM16_DIVISOR);
  }
  return count;
}

void audio_capture_stop() {
  running = false;
  if (initialized && !microphone.end()) {
    lastError = microphone.lastError();
    recoveryBlocked = true;
    REPORT_ERROR(ErrorCode::MicrophoneShutdown, lastError);
    Serial.println("INMP441: I2S shutdown failed; reset the board before retrying.");
  }
  initialized = false;
  receiveOverflowed = false;
}

bool audio_capture_is_running() { return running; }
int audio_capture_last_error() { return lastError; }
