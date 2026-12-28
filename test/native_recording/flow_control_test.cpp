#include <Arduino.h>
#include <algorithm>
#include <cassert>
#include <iostream>
#include "control/commands.h"
#include "diagnostics/error_manager.h"
#include "diagnostics/system_monitor.h"
#include "output/display_control.h"
#include "control/flow_control.h"
#include "control/microphone_control.h"
#include "input/serial_input.h"
#include "output/led.h"
#include "output/log.h"
#include "output/monitor.h"
#include "voice/recording.h"
#include "voice/voice_model.h"

void setup();
void loop();
RecordingMockSerial Serial;
std::vector<std::string> events;
unsigned long now = 0;
bool busy = false, partialPacket = false, serialStartsRecording = false;
bool testBusy = false;
bool voiceTestIsBusy() { return testBusy; }
namespace Bluetooth {
bool initialize() { events.emplace_back("init BLE"); return true; }
void update(bool allow) { assert(allow == (!busy && !testBusy)); events.emplace_back("BLE tick"); }
}
unsigned long millis() { return now; }
void delay(unsigned long duration) { now += duration; events.emplace_back("yield"); }
void initializeSerialInput() { events.emplace_back("init serial"); }
void initializeLED() { events.emplace_back("init LED"); }
void initializeDisplayControl() { events.emplace_back("init display controller"); }
bool initializeDisplay() { events.emplace_back("init OLED"); return true; }
bool voice_model_init() { events.emplace_back("init model"); return false; }
bool initializeMicrophoneControl() { events.emplace_back("start capture"); return true; }
void executeCommand(const char *name, const char *arguments) {
  assert(std::string(name) == "full" && arguments == nullptr);
  events.emplace_back("queue full");
}
void handleSerialInput() {
  events.emplace_back("serial");
  if (serialStartsRecording) busy = true;
}
void handleMicrophoneControl() { events.emplace_back("audio"); }
void voice_model_poll() { assert(!busy); events.emplace_back("voice"); }
void updateCommands() { assert(!partialPacket); events.emplace_back("commands"); }
void updateDisplayControl() {
  assert(!partialPacket && !events.empty() && events.back() == "audio");
  events.emplace_back("display step");
}
namespace Diagnostics {
void initializeMonitor() {
  assert(events.back() == "start capture");
  events.emplace_back("init diagnostics");
}
void updateMonitor() {
  assert(events.back() == (partialPacket ? "audio" : "display step"));
  events.emplace_back("monitor");
}
void processErrors() {
  assert(!busy && !partialPacket && events.back() == "monitor");
  events.emplace_back("errors");
}
}
void updateLog() {
  assert(!busy && !partialPacket && events.back() == "errors");
  events.emplace_back("serial drain");
}
void recording_poll() { events.emplace_back("recorder"); }
bool recording_is_busy() { return busy; }
bool recording_binary_frame_active() { return partialPacket; }
size_t count(const char *event) { return std::count(events.begin(), events.end(), std::string(event)); }

int main() {
  loop(); assert(events.empty());
  setup();
  assert(events.front() == "init serial" && events.back() == "init diagnostics");
  assert(count("init BLE") == 1);
  assert(count("init OLED") == 1 && count("init model") == 1 && count("queue full") == 1);
  const size_t initializedEvents = events.size();
  initializeFlowControl(); assert(events.size() == initializedEvents);

  events.clear(); loop();
  assert(events.front() == "audio" && events.back() == "yield");
  assert(count("audio") == 2 && count("display step") == 1);
  assert(count("serial") == 1 && count("voice") == 1 && count("commands") == 1 && count("recorder") == 1);
  assert(count("monitor") == 1 && count("errors") == 1);
  assert(now == 1 && count("BLE tick") == 1 && count("serial drain") == 1);

  // Binary frame protection pauses all tasks that may print application text;
  // audio capture and recorder progress must keep being serviced.
  busy = partialPacket = true;
  events.clear(); loop();
  assert(count("audio") == 2 && count("recorder") == 1 && count("yield") == 1);
  assert(count("monitor") == 1 && count("errors") == 0);
  assert(count("serial drain") == 0 && count("display step") == 0 && count("commands") == 0 && count("serial") == 0 && count("voice") == 0);

  // During capture, or between binary frames, short display work can proceed
  // while recognition remains paused for the recording.
  partialPacket = false;
  events.clear(); loop();
  assert(count("audio") == 2 && count("display step") == 1 && count("serial") == 1 && count("voice") == 0);
  assert(count("serial drain") == 0);

  // A serial recording request changes gating in the same scheduling pass.
  busy = false; serialStartsRecording = true;
  events.clear(); loop();
  assert(busy && count("serial drain") == 0 && count("voice") == 0 && count("audio") == 2 && count("display step") == 1);
  busy = serialStartsRecording = false;
  events.clear(); loop(); assert(count("voice") == 1 && count("serial drain") == 1);
  std::cout << "PASS: main delegates lifecycle, capture starts after setup, audio precedes bounded display steps, and recorder packet/recognition gates stay effective.\n";
}
