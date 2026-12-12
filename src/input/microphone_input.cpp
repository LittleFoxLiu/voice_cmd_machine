#include "input/microphone_input.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <math.h>

#include "commands.h"

namespace {
namespace Config = MicrophoneInputConfig;
constexpr size_t WINDOW_FRAMES = 0x0100;
constexpr size_t READ_FRAMES = 0x0100;
constexpr uint8_t MAX_READS_PER_LOOP = 0x02;
constexpr int32_t PCM16_DIVISOR = 0x00010000;
constexpr unsigned long REPORT_INTERVAL_MS = 0x03E8;

static_assert(Config::QUIET_THRESHOLD_RMS < Config::LOUD_THRESHOLD_RMS,
              "The quiet threshold must be lower than the loud threshold.");

// Two 32-bit slots give the INMP441 its required 64 SCK pulses per frame.
// L/R is wired to GND, so only the left sample is used for loudness detection.
struct StereoFrame {
  int32_t left;
  int32_t right;
};
static_assert(sizeof(StereoFrame) == 0x08, "Unexpected I2S frame layout.");

I2SClass microphone;
StereoFrame frames[READ_FRAMES];
bool microphoneReady = false;
bool warmupComplete = false;
unsigned long startedAt = 0;
int64_t sampleSum = 0;
uint64_t sampleSquares = 0;
size_t sampleCount = 0;
float lastRms = 0;
bool armed = true;
bool trackingQuiet = false;
bool quietOffSubmitted = false;
unsigned long quietSince = 0;
unsigned long lastTrigger = 0;
unsigned long lastLevelReport = 0;
unsigned long lastErrorReport = 0;
bool errorReported = false;

void resetWindow() {
  sampleSum = 0;
  sampleSquares = 0;
  sampleCount = 0;
}

void evaluateWindow(unsigned long now) {
  const double mean = static_cast<double>(sampleSum) / sampleCount;
  const double meanSquare = static_cast<double>(sampleSquares) / sampleCount;
  const double variance = meanSquare - mean * mean;
  // Removing DC offset prevents a constant bias from looking like loud sound.
  lastRms = static_cast<float>(sqrt(variance > 0 ? variance : 0));
  resetWindow();

  // Track quiet even while armed, so the display can sleep without a prior clap.
  if (lastRms <= Config::QUIET_THRESHOLD_RMS) {
    if (!trackingQuiet) {
      quietSince = now;
      trackingQuiet = true;
    }
    if (!armed && now - quietSince >= Config::QUIET_REARM_MS &&
        now - lastTrigger >= Config::TRIGGER_COOLDOWN_MS) {
      armed = true;
    }
    if (!quietOffSubmitted &&
        now - quietSince >= Config::QUIET_DISPLAY_OFF_MS) {
      quietOffSubmitted = true;
      // Reuse the display command; this module only decides when to call it.
      executeCommand("dark");
      Serial.println("Microphone: quiet timeout; display off.");
    }
  } else {
    trackingQuiet = false;
    quietOffSubmitted = false;
  }

  if (armed && lastRms >= Config::LOUD_THRESHOLD_RMS) {
    armed = false;
    trackingQuiet = false;
    lastTrigger = now;
    // Use the same dispatcher as serial input. This input file owns detection;
    // the automatically registered ahh command owns the OLED output.
    executeCommand("ahh");
  }

  if (Config::LOG_LEVELS && now - lastLevelReport >= REPORT_INTERVAL_MS) {
    Serial.printf("Microphone RMS: %.1f (trigger %u).\n",
                  lastRms, Config::LOUD_THRESHOLD_RMS);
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
  lastRms = 0;
  armed = true;
  trackingQuiet = false;
  quietOffSubmitted = false;
  lastTrigger = startedAt;
  lastLevelReport = startedAt;
  errorReported = false;
  microphoneReady = true;
  Serial.println("INMP441 input initialized: SD=GPIO5, SCK=GPIO6, WS=GPIO7, left channel.");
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
      // Scale to 16-bit amplitude for an easy-to-adjust RMS threshold.
      const int32_t sample = frames[frame].left / PCM16_DIVISOR;
      sampleSum += sample;
      sampleSquares += static_cast<int64_t>(sample) * sample;
      if (++sampleCount == WINDOW_FRAMES) {
        evaluateWindow(millis());
      }
    }
  }
}

float getMicrophoneRms() {
  return lastRms;
}
