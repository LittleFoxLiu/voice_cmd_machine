#include "diagnostics/system_monitor.h"

#include <Arduino.h>
#include "bluetooth/ble_config.h"
#include "bluetooth/ble_transport.h"
#include "commands/voice_test.h"
#include "control/microphone_control.h"
#include "diagnostics/error_manager.h"
#include "input/audio_capture.h"
#include "output/display_control.h"
#include "output/log.h"
#include "voice/recording.h"
#include "voice/voice_model.h"

namespace Diagnostics {
namespace {
uint32_t lastLoop, lastPoll, lastHeapPoll, lastRecording, lastInvalidMusic;
bool micStalled, waiting, processing, displaySlow, musicOld, lowHeap;

// Emit once per observed episode. Error history is independent of these edges.
bool rising(bool &active, bool condition) {
  const bool started = condition && !active;
  active = condition;
  return started;
}

void checkVoice(bool live) {
  const auto model = voice_model_status();
  const uint32_t now = millis();  // Read after the worker snapshot.
  const bool active = live && model.initialized && !model.paused && model.busy;
  const uint32_t wait = now - model.queuedAt;
  const uint32_t run = now - model.startedAt;
  if (rising(waiting, active && !model.started && wait >= Config::JOB_WAIT_MS))
    REPORT_ERROR(ErrorCode::WorkerWaiting, 0, wait, Config::JOB_WAIT_MS);
  if (rising(processing, active && model.started && run >= Config::PROCESSING_MS))
    REPORT_ERROR(ErrorCode::InferenceSlow, 0, run, Config::PROCESSING_MS);
}

void checkBluetooth(bool live) {
  const auto link = Bluetooth::transportStatus();
  // NimBLE callbacks only maintain their existing mailbox and invalid-frame counter.
  const uint32_t invalid = link.invalidMusic - lastInvalidMusic;
  lastInvalidMusic = link.invalidMusic;
  if (invalid) REPORT_ERROR(ErrorCode::BleMusicInvalid, 0, invalid, link.invalidMusic);

  Bluetooth::MusicSample sample;
  uint32_t at = 0;
  const bool valid = live && link.initialized && link.laptopConnected &&
                     Bluetooth::transportMusicSample(sample, at);
  const uint32_t age = static_cast<uint32_t>(millis()) - at;
  // A connected but idle laptop need not send music. Only flag a stale active level.
  constexpr uint32_t limit = Bluetooth::Config::MUSIC_MAX_AGE_MS;
  if (rising(musicOld, valid && sample.level != 0 && age > limit))
    REPORT_ERROR(ErrorCode::BleMusicOld, 0, age, limit);
}
}  // namespace

void initializeMonitor() {
  lastLoop = lastPoll = lastHeapPoll = lastRecording = millis();
}

void updateMonitor() {
  const uint32_t now = millis();
  const uint32_t gap = now - lastLoop;
  lastLoop = now;
  if (gap >= Config::LOOP_MS) REPORT_ERROR(ErrorCode::LoopDelay, 0, gap, Config::LOOP_MS);
  if (now - lastPoll < Config::POLL_MS) return;
  lastPoll = now;

  // DMA should continue draining during recording and manual tests, even in silence.
  const uint32_t sampleGap = now - microphoneLastSamplesAt();
  if (rising(micStalled, audio_capture_is_running() && sampleGap >= Config::SAMPLE_GAP_MS))
    REPORT_ERROR(ErrorCode::MicrophoneStall, 0, sampleGap, Config::SAMPLE_GAP_MS);

  const bool recording = recording_is_busy();
  const bool live = !recording && !voiceTestIsBusy();
  checkVoice(live);
  checkBluetooth(live);

  // A partial binary packet can legitimately suspend the display controller.
  if (recording) lastRecording = now;
  const uint32_t age = now - displayRequestedAt();
  if (rising(displaySlow, displayUpdatePending() && age >= Config::DISPLAY_MS &&
                          now - lastRecording >= Config::DISPLAY_MS))
    REPORT_ERROR(ErrorCode::DisplaySlow, 0, age, Config::DISPLAY_MS);

  if (now - lastHeapPoll >= Config::HEAP_POLL_MS) {
    lastHeapPoll = now;
    const uint32_t freeBytes = ESP.getFreeHeap();
    if (rising(lowHeap, freeBytes < Config::HEAP_MIN_BYTES))
      REPORT_ERROR(ErrorCode::LowHeap, 0, freeBytes, Config::HEAP_MIN_BYTES);
  }
}

void showSystemStatus() {
  const auto model = voice_model_status();
  const auto link = Bluetooth::transportStatus();
  const uint32_t now = millis();
  const bool mic = audio_capture_is_running();
  const bool display = displayUpdatePending();
  const char *voice = !model.initialized ? "off" : voiceTestIsBusy() ? "test" :
                      model.paused || recording_is_busy() ? "paused" :
                      !model.busy ? "idle" : model.started ? "running" : "queued";
  queueSerialFormat(SerialTextKind::Diagnostic,
      "System mic=%u gap_ms=%lu voice=%s job_ms=%lu oledPending=%u oled_ms=%lu "
      "ble=%u light=%u laptop=%u recording=%u heap=%lu\n",
      mic ? 1u : 0u, static_cast<unsigned long>(mic ? now - microphoneLastSamplesAt() : 0),
      voice, static_cast<unsigned long>(model.busy ? now - model.queuedAt : 0),
      display ? 1u : 0u, static_cast<unsigned long>(display ? now - displayRequestedAt() : 0),
      link.initialized ? 1u : 0u, link.lightConnected ? 1u : 0u, link.laptopConnected ? 1u : 0u,
      recording_is_busy() ? 1u : 0u, static_cast<unsigned long>(ESP.getFreeHeap()));
}
}  // namespace Diagnostics
