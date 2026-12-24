#include "commands/voice_test.h"
#include "control/command_handler.h"

#include <Arduino.h>
#include "output/log.h"

#include "control/commands.h"
#include "control/microphone_control.h"
#include "input/audio_capture.h"
#include "voice/recording.h"
#include "voice/voice_model.h"

namespace {
enum class TestPhase { Idle, Waiting, Capturing, Inference };
constexpr unsigned long PREPARATION_MS = 0x03E8;  // 1 s before the LED turns on.
constexpr unsigned long CAPTURE_TIMEOUT_MS = 0x0BB8;  // 3 s to receive 1 s of PCM.
constexpr unsigned long INFERENCE_TIMEOUT_MS = 0x1388;  // 5 s without a result.
TestPhase phase = TestPhase::Idle;
unsigned long phaseStartedAt = 0;
size_t captured = 0;
bool captureLEDActive = false;

void stopCaptureLED() {
  if (!captureLEDActive) return;
  // A direct internal dataset request can take ownership of the shared LED.
  if (!recording_is_busy()) executeCommand("off");
  captureLEDActive = false;
}

void finishTest() {
  stopCaptureLED();
  voice_model_end_test();
  phase = TestPhase::Idle;
  captured = 0;
}

void failTest(const char *message) {
  finishTest();
  Serial.printf("Test: %s.\n", message);
}

void run() {
  if (voiceTestIsBusy()) {
    Serial.println("Test: already in progress.");
    return;
  }
  if (recording_is_busy()) {
    Serial.println("Test: dataset recording is busy; retry afterward.");
    return;
  }
  if (!microphoneControlReadyForRecording()) {
    Serial.println("Test: microphone is unavailable or warming up.");
    return;
  }
  if (!voice_model_is_enabled() || !voice_model_begin_test()) {
    Serial.println("Test: a working trained model is required.");
    return;
  }
  captured = 0;
  phase = TestPhase::Waiting;
  phaseStartedAt = millis();
  executeCommand("off");  // Make the upcoming capture interval visible.
  queueSerialText("Test: wait 1 s, then speak while the LED is on.\r\n");
}

void update() {
  if (!voiceTestIsBusy()) return;
  if (recording_is_busy()) {
    failTest("cancelled because dataset recording took over");
    return;
  }
  if (!microphoneControlReadyForRecording()) {
    failTest("microphone became unavailable");
    return;
  }
  const unsigned long now = millis();
  if (phase == TestPhase::Waiting) {
    if (now - phaseStartedAt >= PREPARATION_MS) {
      phase = TestPhase::Capturing;
      phaseStartedAt = now;
      executeCommand("on");
      captureLEDActive = true;
    }
    return;
  }
  if (phase == TestPhase::Capturing) {
    if (now - phaseStartedAt >= CAPTURE_TIMEOUT_MS) failTest("audio capture timed out");
    return;
  }
  VoicePrediction prediction = {};
  const VoiceModelTestStatus status = voice_model_poll_test(&prediction);
  if (status == VoiceModelTestStatus::Ready) {
    finishTest();
    // Explicit test shows the best label, including unknown/silence/noise, even
    // bypassing live confidence, margin, and confirmation checks. OLED text only.
    executeCommand("voice", prediction.label);
    if (prediction.command != nullptr && prediction.command[0] != '\0') {
      queueSerialFormat("Test: %s %.3f (margin %.3f), features %lu us, inference %lu us.\n",
                    prediction.label, prediction.confidence, prediction.margin,
                    static_cast<unsigned long>(prediction.feature_us),
                    static_cast<unsigned long>(prediction.inference_us));
    }
  } else if (status == VoiceModelTestStatus::Failed) {
    failTest("feature extraction or model inference failed");
  } else if (now - phaseStartedAt >= INFERENCE_TIMEOUT_MS) {
    failTest("model inference timed out");
  }
}

const CommandHandler handler{"test", CommandTarget::VoiceTest, run, update};
}  // namespace

bool voiceTestIsBusy() { return phase != TestPhase::Idle; }

void processVoiceTestAudio(const int16_t *samples, size_t count) {
  if (phase != TestPhase::Capturing || samples == nullptr || count == 0) return;
  const size_t remaining = AudioCaptureConfig::WINDOW_SAMPLES - captured;
  const size_t take = count < remaining ? count : remaining;
  voice_model_process_audio(samples, take);
  captured += take;
  if (captured == AudioCaptureConfig::WINDOW_SAMPLES) {
    stopCaptureLED();
    phase = TestPhase::Inference;
    phaseStartedAt = millis();
  }
}

void voiceTestCaptureError() {
  if (voiceTestIsBusy()) failTest("microphone capture failed; clip discarded");
}
