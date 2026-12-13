#include "control/display_control.h"

#include <Arduino.h>
#include <string.h>

#include "output/monitor.h"

namespace {
enum class UpdatePhase { Idle, HideFrame, Pixels, ShowFrame, Mode };
constexpr uint8_t DISPLAY_OFF = 0xAE;
constexpr uint8_t DISPLAY_NORMAL = 0xA6;
constexpr uint8_t DISPLAY_USE_RAM = 0xA4;
constexpr uint8_t DISPLAY_ON = 0xAF;
constexpr uint8_t HIDE_FRAME[] = {DISPLAY_OFF};
constexpr uint8_t SHOW_FRAME[] = {DISPLAY_NORMAL, DISPLAY_USE_RAM, DISPLAY_ON};
constexpr size_t MAX_MODE_COMMANDS = 0x08;
constexpr uint8_t MAX_TRANSFER_ATTEMPTS = 0x03;
constexpr unsigned long RETRY_INTERVAL_MS = 0x02;
UpdatePhase phase = UpdatePhase::Idle;
size_t frameOffset = 0;
uint8_t modeCommands[MAX_MODE_COMMANDS] = {};
size_t modeCount = 0;
uint8_t failedAttempts = 0;
unsigned long lastFailureAt = 0;
bool retryPending = false;

void finishUpdate() {
  phase = UpdatePhase::Idle;
  frameOffset = modeCount = 0;
  failedAttempts = 0;
  retryPending = false;
}
}  // namespace

void initializeDisplayControl() {
  finishUpdate();
}

bool requestDisplayFrame() {
  if (getDisplayGraphics() == nullptr) return false;
  // The framebuffer is shared, but only the main loop draws or transmits it.
  // A replacement drawing always starts a fresh transfer from offset zero.
  finishUpdate();
  phase = UpdatePhase::HideFrame;
  return true;
}

bool requestDisplayMode(const uint8_t *commands, size_t count) {
  if (getDisplayGraphics() == nullptr || commands == nullptr || count == 0 ||
      count > sizeof(modeCommands)) return false;
  finishUpdate();
  memcpy(modeCommands, commands, count);
  modeCount = count;
  phase = UpdatePhase::Mode;
  return true;
}

void updateDisplayControl() {
  if (phase == UpdatePhase::Idle) return;
  if (retryPending && millis() - lastFailureAt < RETRY_INTERVAL_MS) return;

  bool succeeded = false;
  switch (phase) {
    case UpdatePhase::HideFrame:
      succeeded = sendDisplayCommands(HIDE_FRAME, sizeof(HIDE_FRAME));
      if (succeeded) phase = UpdatePhase::Pixels;
      break;
    case UpdatePhase::Pixels: {
      const size_t remaining = MONITOR_FRAME_BYTES - frameOffset;
      const size_t count = remaining < MONITOR_TRANSFER_BYTES
                               ? remaining : MONITOR_TRANSFER_BYTES;
      succeeded = writeDisplayBufferChunk(frameOffset, count);
      if (succeeded) {
        frameOffset += count;
        if (frameOffset == MONITOR_FRAME_BYTES) phase = UpdatePhase::ShowFrame;
      }
      break;
    }
    case UpdatePhase::ShowFrame:
      succeeded = sendDisplayCommands(SHOW_FRAME, sizeof(SHOW_FRAME));
      if (succeeded) {
        finishUpdate();
        Serial.println("Display: frame acknowledged.");
      }
      break;
    case UpdatePhase::Mode:
      succeeded = sendDisplayCommands(modeCommands, modeCount);
      if (succeeded) finishUpdate();
      break;
    case UpdatePhase::Idle:
      return;
  }

  if (succeeded) {
    failedAttempts = 0;
    retryPending = false;
  } else {
    lastFailureAt = millis();
    retryPending = true;
    if (++failedAttempts >= MAX_TRANSFER_ATTEMPTS) {
      finishUpdate();
      Serial.println("Display: update failed; request a new display command to retry.");
    }
  }
}

bool displayUpdatePending() {
  return phase != UpdatePhase::Idle;
}
