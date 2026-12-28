// Host-only diagnostics regression. Link the real command registry, monitor and serial queue.
#include <Arduino.h>
#include <cstring>
#include "bluetooth/ble_transport.h"
#include "commands/voice_test.h"
#include "control/commands.h"
#include "control/microphone_control.h"
#include "diagnostics/error_manager.h"
#include "diagnostics/error_messages.h"
#include "diagnostics/system_monitor.h"
#include "output/display_control.h"
#include "output/log.h"
#include "voice/recording.h"
#include "voice/voice_model.h"

RecordingMockSerial Serial;
namespace {
uint32_t now = UINT32_MAX - 50, lastAudio = 0, displayAt = 0, musicAt = 0;
bool recording, testing, microphone, display;
VoiceModelStatus model = {};
Bluetooth::TransportStatus linkStatus;
void advance(uint32_t duration) {
  while (duration >= Diagnostics::Config::POLL_MS) {
    now += Diagnostics::Config::POLL_MS;
    Diagnostics::updateMonitor();
    duration -= Diagnostics::Config::POLL_MS;
  }
  now += duration;
}
std::string drain() {
  for (size_t i = 0; i < SERIAL_TEXT_SLOTS; ++i) updateLog();
  std::string result(Serial.output.begin(), Serial.output.end());
  Serial.output.clear();
  return result;
}
void clear() {
  executeCommand("errorclear");
  assert(Diagnostics::statistics().total == 0);
  assert(drain().find("history cleared") != std::string::npos);
}
}  // namespace

unsigned long millis() { return now; }
bool recording_is_busy() { return recording; }
bool recording_binary_frame_active() { return recording; }
bool voiceTestIsBusy() { return testing; }
VoiceModelStatus voice_model_status() { return model; }
bool audio_capture_is_running() { return microphone; }
uint32_t microphoneLastSamplesAt() { return lastAudio; }
bool displayUpdatePending() { return display; }
uint32_t displayRequestedAt() { return displayAt; }
namespace Bluetooth {
TransportStatus transportStatus() { return linkStatus; }
bool transportMusicSample(MusicSample &sample, uint32_t &at) {
  sample.level = 5;
  at = musicAt;
  return true;
}
}

int main() {
  using namespace Diagnostics;
  Serial.writable = 256;
  Serial.writeLimit = 256;
  REPORT_ERROR(ErrorCode::DisplayTransfer, 2, 12, 16);
  now += 100;  // Cross the millis rollover inside the suppression interval.
  REPORT_ERROR(ErrorCode::DisplayTransfer, 2, 9, 16);
  auto s = statistics();
  assert(s.total == 2 && s.pending == 1 && s.suppressed == 1);
  assert(s.last.occurrences == 2 && s.last.value == 9 && s.last.at == now);
  setSerialTraceFocus(true);
  processErrors();
  assert(statistics().pending == 1 && !serialQueueStatus().pending);
  executeCommand("errorlast");
  const auto line = drain();
  assert(line.find("[E2002]") != std::string::npos && line.find("drv=2") != std::string::npos);
  assert(line.find("9/16 n=2") != std::string::npos);
  assert((line.find("diagnostics_test.cpp:main:") != std::string::npos) == (DIAGNOSTICS_SOURCE != 0));
  setSerialTraceFocus(false);
  now += Config::REPEAT_MS;
  REPORT_ERROR(ErrorCode::DisplayTransfer, 5, 0, 16);
  assert(statistics().pending == 2);
  processErrors();
  assert(statistics().pending == 1 && drain().find("12/16 n=1") != std::string::npos);
  clear();

  // Worst case for every catalogue entry must still have its final newline.
  for (unsigned i = 0; i < static_cast<unsigned>(ErrorCode::Count); ++i) {
    REPORT_ERROR(static_cast<ErrorCode>(i), INT32_MIN, UINT32_MAX, UINT32_MAX);
    Event e = statistics().last;
    e.at = e.occurrences = UINT32_MAX;
#if DIAGNOSTICS_SOURCE
    e.source = {"path\\long_diagnostic_filename_for_bounds.cpp", "long_diagnostic_function_for_bounds", UINT16_MAX};
#endif
    char buffer[SERIAL_TEXT_BYTES + 1];
    formatError(e, buffer, sizeof(buffer));
    const size_t length = std::strlen(buffer);
    assert(length && length <= SERIAL_TEXT_BYTES && buffer[length - 1] == '\n');
  }
  s = statistics();
  assert(s.pending == Config::QUEUE_SIZE && s.dropped == s.total - s.pending);
  assert(s.last.code == ErrorCode::RecordArguments);
  for (size_t i = 0; i < SERIAL_TEXT_SLOTS; ++i) assert(queueSerialText("occupied\n"));
  processErrors();
  assert(statistics().pending == s.pending && !serialQueueStatus().messageDrops);
  drain();
  executeCommand("errorstatus");
  assert(drain().find("suppressed=0") != std::string::npos);
  clear();

  now = UINT32_MAX - 150;
  initializeMonitor();
  model = {true, false, true, false, now, 0};
  displayAt = musicAt = now;
  display = recording = true;
  advance(2000);
  assert(!statistics().total);  // Recording guards, no mic and no laptop.
  recording = display = false;
  testing = true;
  advance(1000);
  assert(!statistics().total);
  testing = false;
  advance(100);
  assert(statistics().last.code == ErrorCode::WorkerWaiting);
  model.started = true;
  model.startedAt = now;
  advance(800);
  assert(statistics().last.code == ErrorCode::InferenceSlow);
  model.busy = false;
  microphone = true;
  lastAudio = now;
  advance(600);
  assert(statistics().last.code == ErrorCode::MicrophoneStall);
  const auto stalled = statistics().total;
  advance(500);
  assert(statistics().total == stalled);
  clear();
  assert(microphone && model.initialized);
  microphone = false;
  display = true;
  displayAt = now;
  advance(1500);
  assert(statistics().last.code == ErrorCode::DisplaySlow);
  linkStatus.initialized = linkStatus.laptopConnected = true;
  advance(100);
  assert(statistics().last.code == ErrorCode::BleMusicOld);
  linkStatus.invalidMusic += 3;
  advance(100);
  assert(statistics().last.code == ErrorCode::BleMusicInvalid && statistics().last.value == 3);
  ESP.available = 100;
  advance(1000);
  assert(statistics().last.code == ErrorCode::LowHeap);
  now += Config::LOOP_MS;
  updateMonitor();
  assert(statistics().last.code == ErrorCode::LoopDelay);
  executeCommand("systemstatus");
  assert(drain().find("heap=100") != std::string::npos);
}
