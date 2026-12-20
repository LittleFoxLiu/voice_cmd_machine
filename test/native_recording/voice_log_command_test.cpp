#include <Arduino.h>
#include <cassert>
#include <string>

#include "control/commands.h"
#include "voice/generated/voice_model_data.h"
#include "voice/voice_model_config.h"
#include <cstdio>

RecordingMockSerial Serial;
namespace VoiceModelData {
const char sha256[] = "logger-native-fixture";
const float confidence_threshold = 0.8f;
}
namespace {
bool busy = false;
std::string output() { return std::string(Serial.output.begin(), Serial.output.end()); }
void publish(const char *information) { executeCommand("log", information); }
void tick(unsigned count = 1) { while (count--) updateCommands(); }
}
bool recording_binary_frame_active() { return busy; }
bool recording_is_busy() { return busy; }
bool voice_model_is_enabled() { return true; }

int main() {
  Serial.writable = 256;
  Serial.writeLimit = 256;
  publish("before-start");
  tick();
  assert(Serial.output.empty());
  executeCommand("vlog");
  tick(4); // Generic begin plus three voice metadata messages.
  assert(output().find("LOG_BEGIN,1") != std::string::npos);
  assert(output().find("before-start") == std::string::npos);
  publish("VLOG,100,white_light,0.95,0.8,1,accepted,16000,75,50000,14000,5,0,0,1");
  tick();
  publish("temperature,23.5");
  tick();
  assert(output().find("LOG,4,VLOG,") != std::string::npos);
  char setting[64];
  std::snprintf(setting, sizeof(setting), "single_above=%.6f", VoiceModelConfig::SINGLE_RESULT_CONFIDENCE);
  assert(output().find(setting) != std::string::npos);
  std::snprintf(setting, sizeof(setting), "confidence=%.6f", VoiceModelConfig::MIN_CONFIDENCE);
  assert(output().find(setting) != std::string::npos);
  std::snprintf(setting, sizeof(setting), "block_ms=%lu", static_cast<unsigned long>(VoiceModelConfig::COMMAND_BLOCK_MS));
  assert(output().find(setting) != std::string::npos);
  assert(output().find("rearm=reject") != std::string::npos);
  assert(output().find(",1,accepted,") != std::string::npos);
  assert(output().find("LOG,5,temperature,23.5") != std::string::npos);
  // The output backend copies caller-owned information immediately.
  char temporary[] = "temporary";
  publish(temporary);
  temporary[0] = 'X';
  tick();
  assert(output().find("LOG,6,temporary") != std::string::npos);
  // Backpressure must not write or block. A bounded queue reports overflow.
  Serial.writable = 0;
  size_t before = Serial.output.size();
  for (unsigned i = 0; i < 10; ++i) { publish("pending"); tick(); }
  assert(Serial.output.size() == before);
  executeCommand("vstop");
  Serial.writable = 256;
  busy = true;
  tick();
  assert(Serial.output.size() == before);
  busy = false;
  tick(10);
  assert(output().find("LOG_END,received=16,emitted=14,dropped=2,short_writes=0") != std::string::npos);
  before = Serial.output.size();
  publish("after-stop");
  tick();
  assert(Serial.output.size() == before);
  // A separate status command retains the same logger updater.
  executeCommand("vlog");
  tick(4);
  publish("after-restart");
  executeCommand("vstat");
  tick();
  assert(output().find("LOG,4,after-restart") != std::string::npos);
  publish("bad\nmultiline");
  publish(std::string(192, 'a').c_str());
  executeCommand("vstop");
  tick();
  assert(output().find("LOG_END,received=6,emitted=4,dropped=2,short_writes=0") != std::string::npos);
}
