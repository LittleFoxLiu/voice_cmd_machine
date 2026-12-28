#include <Arduino.h>
#include <cassert>
#include <string>

#include "control/commands.h"
#include "output/log.h"
#include "voice/generated/voice_model_data.h"
#include "voice/voice_model_config.h"
#include <cstdio>

RecordingMockSerial Serial;
unsigned long millis() { return 0; }
namespace VoiceModelData {
const char sha256[] = "logger-native-fixture";
const float confidence_threshold = 0.8f;
}
namespace {
bool busy = false;
std::string output() { return std::string(Serial.output.begin(), Serial.output.end()); }
void publish(const char *information) { executeCommand("log", information); }
void tick(unsigned count = 1) { while (count--) { updateCommands(); updateLog(); } }
}
bool recording_binary_frame_active() { return busy; }
bool recording_is_busy() { return busy; }
bool voice_model_is_enabled() { return true; }

int main() {
  Serial.writable = 256;
  Serial.writeLimit = 256;
  // Normal lines work without any active command. They survive a trace start.
  assert(queueSerialFormat("startup %u\n", 7u));
  updateCommands();
  assert(Serial.output.empty());
  tick();
  assert(output() == "startup 7\n");
  Serial.output.clear();
  publish("before-start");
  tick();
  assert(Serial.output.empty());
  executeCommand("vlog");
  // Only trace data and explicit diagnostics may consume slots during vlog.
  assert(serialTraceFocused());
  assert(!queueSerialText("Display: frame acknowledged.\r\n"));
  assert(!queueSerialFormat("BLE: enabled=%u\n", 1u));
  assert(serialQueueStatus().pending == 4 && serialQueueStatus().messageDrops == 0);
  tick(4); // Generic begin plus three voice metadata messages.
  assert(queueSerialFormat(SerialTextKind::Diagnostic, "VOICE_STATUS initialized=%u\n", 1u));
  tick();
  assert(output().find("VOICE_STATUS initialized=1\n") != std::string::npos);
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
  assert(serialTraceFocused());
  assert(!queueSerialText("quiet timeout\n"));
  assert(serialQueueStatus().messageDrops == 0);
  Serial.writable = 256;
  busy = true;
  tick();
  assert(Serial.output.size() == before);
  busy = false;
  tick(10);
  assert(output().find("LOG_END,received=16,emitted=14,dropped=2,short_writes=0") != std::string::npos);
  assert(!serialTraceFocused());
  assert(queueSerialText("resumed\n"));
  tick();
  assert(output().find("short_writes=0\nresumed\n") != std::string::npos);
  assert(output().find("Display:") == std::string::npos);
  assert(output().find("BLE:") == std::string::npos);
  assert(output().find("quiet timeout") == std::string::npos);
  before = Serial.output.size();
  publish("after-stop");
  tick();
  assert(Serial.output.size() == before);
  // The new trace keeps messages already in the shared queue.
  assert(queueSerialText("ordinary before trace\n"));
  executeCommand("vlog");
  tick(5);
  assert(output().find("ordinary before trace\n\nLOG_BEGIN,1\n") != std::string::npos);
  publish("after-restart");
  executeCommand("vstat");
  tick(2);
  assert(output().find("LOG_STATUS,collecting=1,pending=1,received=4,dropped=0") != std::string::npos);
  assert(output().find("LOG,4,after-restart") != std::string::npos);
  publish("bad\nmultiline");
  publish(std::string(192, 'a').c_str());
  executeCommand("vstop");
  tick();
  assert(output().find("LOG_END,received=6,emitted=4,dropped=2,short_writes=0") != std::string::npos);

  // Ordinary messages and long voice status lines survive congestion and recording.
  Serial.output.clear();
  const std::string longest = std::string(SERIAL_TEXT_BYTES - 1, 'a') + "\n";
  assert(queueSerialFormat("%s", longest.c_str()));
  assert(!queueSerialFormat("%s!", longest.c_str()));
  Serial.writable = 255;
  tick();
  assert(Serial.output.empty());
  Serial.writable = 256;
  busy = true;
  tick();
  assert(Serial.output.empty());
  busy = false;
  tick();
  assert(output() == longest);

  // Neither a short write nor a zero-byte write may duplicate or truncate a line.
  Serial.output.clear();
  Serial.writeLimit = 0;
  assert(queueSerialText("first\n"));
  assert(queueSerialText("second\n"));
  tick();
  assert(Serial.output.empty());
  Serial.writeLimit = 3;
  tick();
  assert(output() == "fir");
  tick(4);
  assert(output() == "first\nsecond\n");
  Serial.writeLimit = 256;

  // A full queue cannot be reset by vlog. Drops of ordinary output are separate.
  for (size_t i = 0; i < SERIAL_TEXT_SLOTS; ++i) assert(queueSerialText("keep\n"));
  assert(!queueSerialText("overflow\n"));
  executeCommand("vlog");
  assert(Serial.logs.back() == "LOG_ERROR,queue_full");
  assert(!serialTraceFocused());
  assert(serialQueueStatus().messageDrops == 2);
  tick(SERIAL_TEXT_SLOTS);
  assert(serialQueueStatus().pending == 0 && output().find("overflow") == std::string::npos);
  executeCommand("vlog");
  tick(4);
  publish("final");
  executeCommand("vstop");
  Serial.writeLimit = 3;
  tick();
  Serial.writeLimit = 256;
  tick();
  assert(serialTraceFocused());
  assert(!queueSerialText("between final row and marker\n"));
  tick();
  assert(!serialTraceFocused());
  assert(output().find("LOG,4,final\nLOG_END,received=4,emitted=4,dropped=0,short_writes=1") != std::string::npos);
}
