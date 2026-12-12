#include "input/microphone_input.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <limits.h>

#include "commands.h"

namespace {
namespace Config = MicrophoneInputConfig;
constexpr size_t WINDOW_FRAMES = 0x0100;
constexpr size_t READ_FRAMES = 0x0100;
constexpr uint8_t MAX_READS_PER_LOOP = 0x02;
constexpr int32_t PCM16_DIVISOR = 0x00010000;
constexpr unsigned long REPORT_INTERVAL_MS = 0x03E8;
constexpr uint64_t CALIBRATION_FRAMES =
    static_cast<uint64_t>(Config::SAMPLE_RATE_HZ) *
    Config::BACKGROUND_CALIBRATION_MS / 0x03E8;
// A completely silent calibration still needs a nonzero comparison threshold.
constexpr float MINIMUM_BACKGROUND_PEAK = 1.0f;

static_assert(Config::LOUD_PEAK_MULTIPLIER > 1.0f,
              "The loud peak multiplier must be greater than one.");
static_assert(CALIBRATION_FRAMES > 0, "Background calibration must capture audio.");

// Two 32-bit slots give the INMP441 its required 64 SCK pulses per frame.
// L/R is wired to GND, so only the left sample is used for loudness detection.
struct StereoFrame {
  int32_t left;
  int32_t right;
};
static_assert(sizeof(StereoFrame) == 0x08, "Unexpected I2S frame layout.");

enum class SoundState { Quiet, Loud };

I2SClass microphone;
StereoFrame frames[READ_FRAMES];
bool microphoneReady = false;
bool warmupComplete = false;
unsigned long startedAt = 0;
int64_t sampleSum = 0;
int32_t sampleMinimum = INT32_MAX;
int32_t sampleMaximum = INT32_MIN;
size_t sampleCount = 0;
float lastPeak = 0;
float backgroundPeak = 0;
float loudThreshold = 0;
uint64_t calibrationFrames = 0;
bool backgroundCalibrated = false;
SoundState soundState = SoundState::Quiet;
bool quietOffSubmitted = false;
unsigned long quietSince = 0;
unsigned long lastLevelReport = 0;
unsigned long lastErrorReport = 0;
bool errorReported = false;

void resetWindow() {
  sampleSum = 0;
  sampleMinimum = INT32_MAX;
  sampleMaximum = INT32_MIN;
  sampleCount = 0;
}

void evaluateWindow(unsigned long now) {
  const double mean = static_cast<double>(sampleSum) / sampleCount;
  // Maximum absolute deviation from the mean: detect either waveform polarity
  // without treating a constant electrical offset as sound. No RMS or variance.
  const double positivePeak = sampleMaximum - mean;
  const double negativePeak = mean - sampleMinimum;
  lastPeak = static_cast<float>(positivePeak > negativePeak ? positivePeak : negativePeak);
  const size_t capturedFrames = sampleCount;
  resetWindow();

  if (!backgroundCalibrated) {
    if (lastPeak > backgroundPeak) {
      backgroundPeak = lastPeak;
    }
    // Count captured samples, so empty reads cannot complete calibration.
    calibrationFrames += capturedFrames;
    if (calibrationFrames >= CALIBRATION_FRAMES) {
      const float referencePeak = backgroundPeak > MINIMUM_BACKGROUND_PEAK
                                      ? backgroundPeak : MINIMUM_BACKGROUND_PEAK;
      loudThreshold = referencePeak * Config::LOUD_PEAK_MULTIPLIER;
      backgroundCalibrated = true;
      soundState = SoundState::Quiet;
      quietSince = now;
      Serial.printf("INMP441: background peak %.1f; loud threshold %.1f.\n",
                    backgroundPeak, loudThreshold);
    }
    return;
  }

  // One threshold classifies every window as either quiet or loud.
  const SoundState nextState = lastPeak > loudThreshold
                                   ? SoundState::Loud : SoundState::Quiet;
  if (nextState != soundState) {
    soundState = nextState;
    if (soundState == SoundState::Loud) {
      quietOffSubmitted = false;
      executeCommand("ahh");
    } else {
      quietSince = now;
    }
  }

  if (soundState == SoundState::Quiet && !quietOffSubmitted &&
      now - quietSince >= Config::QUIET_DISPLAY_OFF_MS) {
    quietOffSubmitted = true;
    executeCommand("dark");
    Serial.println("Microphone: quiet timeout; display off.");
  }

  if (Config::LOG_LEVELS && now - lastLevelReport >= REPORT_INTERVAL_MS) {
    Serial.printf("Microphone peak: %.1f; background: %.1f; threshold: %.1f; %s.\n",
                  lastPeak, backgroundPeak, loudThreshold,
                  soundState == SoundState::Loud ? "loud" : "quiet");
    lastLevelReport = now;
  }
}
}  // namespace

bool initializeMicrophoneInput() {
  if (microphoneReady) {
    return true;
  }

  // setPins order is BCLK, WS, data OUT, data IN, optional MCLK.
  microphone.setPins(Config::SCK_PIN, Config::WS_PIN, -1, Config::SD_PIN);
  if (!microphone.begin(I2S_MODE_STD, Config::SAMPLE_RATE_HZ,
                        I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.printf("INMP441: I2S initialization failed (code %d).\n", microphone.lastError());
    microphone.end();
    return false;
  }

  startedAt = millis();
  warmupComplete = false;
  resetWindow();
  lastPeak = 0;
  backgroundPeak = 0;
  loudThreshold = 0;
  calibrationFrames = 0;
  backgroundCalibrated = false;
  soundState = SoundState::Quiet;
  quietOffSubmitted = false;
  quietSince = startedAt;
  lastLevelReport = startedAt;
  errorReported = false;
  microphoneReady = true;
  Serial.println("INMP441 input initialized: SD=GPIO5, SCK=GPIO6, WS=GPIO7, left channel.");
  Serial.printf("INMP441: keep surroundings quiet for %lu ms of background calibration after warmup.\n",
                Config::BACKGROUND_CALIBRATION_MS);
  return true;
}

void handleMicrophoneInput() {
  if (!microphoneReady) {
    return;
  }

  // Poll DMA without waiting; serial input and active commands keep running.
  // Process a bounded number of buffers even when audio has accumulated.
  for (uint8_t read = 0; read < MAX_READS_PER_LOOP; ++read) {
    size_t bytesRead = 0;
    const esp_err_t result = i2s_channel_read(microphone.rxChan(), frames,
                                             sizeof(frames), &bytesRead, 0);
    if (result != ESP_OK && result != ESP_ERR_TIMEOUT) {
      const unsigned long now = millis();
      if (!errorReported || now - lastErrorReport >= REPORT_INTERVAL_MS) {
        Serial.printf("INMP441: I2S read failed (code %d).\n", result);
        lastErrorReport = now;
        errorReported = true;
      }
      return;
    }
    if (bytesRead == 0) {
      return;
    }
    if (!warmupComplete) {
      if (millis() - startedAt < Config::STARTUP_IGNORE_MS) {
        resetWindow();
        continue;
      }
      warmupComplete = true;
    }

    const size_t frameCount = bytesRead / sizeof(StereoFrame);
    for (size_t frame = 0; frame < frameCount; ++frame) {
      // INMP441's signed 24-bit sample occupies the high bits of a 32-bit slot.
      // Scale to 16-bit amplitude for comparison against the initial background peak.
      const int32_t sample = frames[frame].left / PCM16_DIVISOR;
      sampleSum += sample;
      if (sample < sampleMinimum) {
        sampleMinimum = sample;
      }
      if (sample > sampleMaximum) {
        sampleMaximum = sample;
      }
      if (++sampleCount == WINDOW_FRAMES) {
        evaluateWindow(millis());
      }
    }
  }
}

float getMicrophonePeak() {
  return lastPeak;
}
