#include <Arduino.h>
#include <algorithm>
#include <cassert>
#include <iostream>

#include "control/commands.h"
#include "control/command_handler.h"
#include "control/microphone_control.h"
#include "commands/voice_test.h"
#include "input/audio_capture.h"
#include "input/serial_input.h"
#include "voice/recording.h"
#include "voice/voice_model.h"

RecordingMockSerial Serial;
unsigned long now = 100;
unsigned long millis() { return now; }
bool datasetBusy = false, microphoneReady = true, modelEnabled = true;
bool modelSession = false, ledOn = false;
unsigned beginCalls = 0, endCalls = 0, datasetStarts = 0, statusCalls = 0;
size_t lastClipSamples = 0;
std::vector<int16_t> modelSamples;
std::vector<std::string> shownLabels;
std::vector<unsigned long> ledOnAt, ledOffAt;
VoiceModelTestStatus nextStatus = VoiceModelTestStatus::Pending;
VoicePrediction nextPrediction = {"white_light", "voice", 0.383f, 0.117f, 50442, 13934, false, true};

bool recording_is_busy() { return datasetBusy; }
bool recording_binary_frame_active() { return false; }
bool microphoneControlReadyForRecording() { return microphoneReady; }
bool voice_model_is_enabled() { return modelEnabled; }
bool recording_start(const char *, uint32_t) { ++datasetStarts; return true; }
bool voice_model_begin_test() {
  assert(!modelSession); ++beginCalls; modelSession = true; modelSamples.clear(); return true;
}
void voice_model_end_test() {
  assert(modelSession); ++endCalls; modelSession = false; lastClipSamples = modelSamples.size();
}
void voice_model_process_audio(const int16_t *samples, size_t count) {
  assert(modelSession && ledOn && count > 0);
  modelSamples.insert(modelSamples.end(), samples, samples + count);
  assert(modelSamples.size() <= AudioCaptureConfig::WINDOW_SAMPLES);
}
VoiceModelTestStatus voice_model_poll_test(VoicePrediction *prediction) {
  assert(modelSession && !ledOn && modelSamples.size() == AudioCaptureConfig::WINDOW_SAMPLES);
  *prediction = nextPrediction; return nextStatus;
}
namespace {
void reportStatus() { ++statusCalls; }
void turnOn() { ledOn = true; ledOnAt.push_back(now); }
void turnOff() { ledOn = false; ledOffAt.push_back(now); }
void show(const char *label) {
  assert(label && !voiceTestIsBusy() && !modelSession && !ledOn);
  shownLabels.emplace_back(label);
}
const CommandHandler statusHandler{"recordstatus", CommandTarget::Recording, reportStatus};
const CommandHandler onHandler{"on", CommandTarget::LED, turnOn};
const CommandHandler offHandler{"off", CommandTarget::LED, turnOff};
const CommandHandler voiceHandler{"voice", CommandTarget::Display, show};
}
void input(const char *value) {
  while (*value) Serial.input.push_back(static_cast<unsigned char>(*value++));
  do { handleSerialInput(); } while (!Serial.input.empty());
}
void beginCapture() {
  input("test\n"); assert(voiceTestIsBusy() && !ledOn && modelSession);
  now += 1000; updateCommands(); assert(ledOn);
}
void completeClip() {
  std::vector<int16_t> samples(AudioCaptureConfig::WINDOW_SAMPLES + 16, -123);
  processVoiceTestAudio(samples.data(), samples.size());
  assert(!ledOn && voiceTestIsBusy() && modelSamples.size() == AudioCaptureConfig::WINDOW_SAMPLES);
}
int main() {
  initializeSerialInput();
  const int16_t sample = 123;
  input("test\n"); assert(voiceTestIsBusy() && !ledOn && beginCalls == 1);
  processVoiceTestAudio(&sample, 1); assert(modelSamples.empty());
  input("test\n"); assert(beginCalls == 1);  // Repeated requests cannot reset the active clip.
  input("record hello 1\n"); assert(datasetStarts == 0 && voiceTestIsBusy());
  input("recordstatus\n"); assert(statusCalls == 1 && voiceTestIsBusy());
  // Other Recording-target commands cannot replace the test update callback.
  now += 999; updateCommands(); assert(!ledOn);
  ++now; updateCommands(); assert(ledOn && ledOnAt.back() == 1100);
  std::vector<int16_t> waveform(AudioCaptureConfig::WINDOW_SAMPLES + 9);
  for (size_t i = 0; i < waveform.size(); ++i) waveform[i] = static_cast<int16_t>(static_cast<int>(i) - 8000);
  processVoiceTestAudio(waveform.data(), 15000); assert(ledOn && modelSamples.size() == 15000);
  now += 1000;
  processVoiceTestAudio(waveform.data() + 15000, waveform.size() - 15000);
  assert(!ledOn && ledOffAt.back() - ledOnAt.back() == 1000);
  assert(modelSamples.size() == 16000 && std::equal(modelSamples.begin(), modelSamples.end(), waveform.begin()));
  processVoiceTestAudio(&sample, 1); assert(modelSamples.size() == 16000);
  updateCommands(); assert(voiceTestIsBusy() && shownLabels.empty());
  nextStatus = VoiceModelTestStatus::Ready; updateCommands();
  assert(!voiceTestIsBusy() && !modelSession && lastClipSamples == 16000);
  assert(shownLabels.size() == 1 && shownLabels.back() == "white_light");  // Low confidence still displays.

  assert(std::any_of(Serial.logs.begin(), Serial.logs.end(), [](const std::string &line) {
    return line.find("Test: white_light ") == 0;
  }));
  // Reject predictions keep the requested OLED behavior but have no serial result line.
  for (const char *label : {"silence", "noise", "unknown"}) {
    nextPrediction.label = label; nextPrediction.command = nullptr;
    const size_t beforeShown = shownLabels.size(), beforeLogs = Serial.logs.size();
    beginCapture(); completeClip(); updateCommands();
    assert(shownLabels.size() == beforeShown + 1 && shownLabels.back() == label);
    for (size_t i = beforeLogs; i < Serial.logs.size(); ++i) {
      assert(Serial.logs[i].find(std::string("Test: ") + label + " ") != 0);
    }
  }

  const size_t previousResults = shownLabels.size();
  nextStatus = VoiceModelTestStatus::Pending;
  beginCapture(); voiceTestCaptureError();
  assert(!voiceTestIsBusy() && !ledOn && !modelSession && shownLabels.size() == previousResults);
  beginCapture(); microphoneReady = false; updateCommands(); microphoneReady = true;
  assert(!voiceTestIsBusy() && !ledOn && !modelSession);
  beginCapture(); now += 3000; updateCommands();
  assert(!voiceTestIsBusy() && !ledOn && !modelSession);
  beginCapture(); completeClip(); now += 5000; updateCommands();
  assert(!voiceTestIsBusy() && !ledOn && !modelSession);
  nextStatus = VoiceModelTestStatus::Failed;
  beginCapture(); completeClip(); updateCommands();
  assert(!voiceTestIsBusy() && !ledOn && !modelSession && shownLabels.size() == previousResults);

  // An internal dataset takeover leaves its LED alone while cancelling the test.
  beginCapture(); datasetBusy = true; updateCommands();
  assert(!voiceTestIsBusy() && !modelSession && ledOn); datasetBusy = false; executeCommand("off");
  const unsigned beforeRejected = beginCalls;
  datasetBusy = true; input("test\n"); datasetBusy = false;
  microphoneReady = false; input("test\n"); microphoneReady = true;
  modelEnabled = false; input("test\n"); modelEnabled = true;
  assert(!voiceTestIsBusy() && beginCalls == beforeRejected && beginCalls == endCalls);
  input("record hello 1\n"); assert(datasetStarts == 1);
  std::cout << "PASS: serial test dispatch, 1s delay, exact shared 16000-sample clip, capture LED, raw prediction OLED dispatch, recording exclusion, independent update scheduling, repeated requests and failure cleanup.\n";
}
