#include "control/microphone_control.h"

#include <Arduino.h>
#include <limits.h>

#include "control/commands.h"
#include "commands/voice_test.h"
#include "input/audio_capture.h"
#include "voice/recording.h"
#include "voice/voice_model.h"

namespace {
namespace Config = MicrophoneControlConfig;
constexpr size_t WINDOW_FRAMES = 0x0100;
constexpr size_t READ_FRAMES = 0x0100;
constexpr uint8_t MAX_READS_PER_LOOP = 0x02;
constexpr unsigned long REPORT_INTERVAL_MS = 0x03E8;
constexpr uint64_t CALIBRATION_FRAMES =
    static_cast<uint64_t>(Config::SAMPLE_RATE_HZ) *
    Config::BACKGROUND_CALIBRATION_MS / 0x03E8;
// A completely silent calibration still needs a nonzero comparison threshold.
constexpr float MINIMUM_BACKGROUND_PEAK = 1.0f;

static_assert(Config::LOUD_PEAK_MULTIPLIER > 1.0f,
              "The loud peak multiplier must be greater than one.");
static_assert(CALIBRATION_FRAMES > 0, "Background calibration must capture audio.");

enum class SoundState { Quiet, Loud };

int16_t samples[READ_FRAMES];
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
bool quietResetPending = false;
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
      // Loudness only resets quiet tracking; it must never overwrite voice text.
      quietOffSubmitted = false;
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

bool initializeMicrophoneControl() {
  if (microphoneReady) {
    return true;
  }

  if (!audio_capture_init() || !audio_capture_start()) {
    Serial.printf("INMP441: I2S initialization failed (code %d).\n", audio_capture_last_error());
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
  quietResetPending = false;
  quietSince = startedAt;
  lastLevelReport = startedAt;
  errorReported = false;
  microphoneReady = true;
  Serial.println("INMP441 input initialized: SD=GPIO5, SCK=GPIO6, WS=GPIO7, left channel.");
  Serial.printf("INMP441: keep surroundings quiet for %lu ms of background calibration after warmup.\n",
                Config::BACKGROUND_CALIBRATION_MS);
  return true;
}

void handleMicrophoneControl() {
  if (!microphoneReady) {
    return;
  }

  // Poll DMA without waiting; serial input and active commands keep running.
  // Process a bounded number of buffers even when audio has accumulated.
  for (uint8_t read = 0; read < MAX_READS_PER_LOOP; ++read) {
    const size_t count = audio_capture_read(samples, READ_FRAMES);
    if (audio_capture_last_error() != 0) {
      const unsigned long now = millis();
      resetWindow();
      quietResetPending = true;
      voiceTestCaptureError();
      voice_model_reset_audio();
      recording_capture_error();
      if (!recording_is_busy() && (!errorReported || now - lastErrorReport >= REPORT_INTERVAL_MS)) {
        Serial.printf("INMP441: I2S read failed (code %d).\n", audio_capture_last_error());
        lastErrorReport = now;
        errorReported = true;
      }
      return;
    }
    if (count == 0) return;
    if (!warmupComplete) {
      if (millis() - startedAt < Config::STARTUP_IGNORE_MS) {
        resetWindow();
        continue;
      }
      warmupComplete = true;
    }

    if (quietResetPending) {
      // Missing audio is not evidence of quiet. Start a fresh five-second
      // interval only when actual samples resume after a capture failure.
      quietSince = millis();
      quietOffSubmitted = false;
      soundState = SoundState::Quiet;
      quietResetPending = false;
    }

    // Dataset recording and local inference receive exactly the same signed,
    // mono 16-bit waveform. Neither opens its own I2S reader.
    if (voiceTestIsBusy()) {
      processVoiceTestAudio(samples, count);
      resetWindow();
      continue;
    }
    const bool collecting = recording_is_busy();
    recording_process_audio(samples, count);
    voice_model_process_audio(samples, count);
    if (collecting) {
      resetWindow();
      continue;
    }
    for (size_t frame = 0; frame < count; ++frame) {
      const int32_t sample = samples[frame];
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

// Recording starts only after the microphone's power-on settling interval.
bool microphoneControlReadyForRecording() {
  return microphoneReady && warmupComplete && audio_capture_is_running();
}

void microphonePauseRecognitionForRecording() {
  voice_model_pause_for_recording();
}

void microphoneNoteVoiceActivity() {
  quietOffSubmitted = false;
  quietSince = millis();
}
