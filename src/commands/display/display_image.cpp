#include "control/command_handler.h"
#include "control/microphone_control.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <Adafruit_GFX.h>

#include "output/display_control.h"
#include "output/monitor.h"

namespace {
constexpr int16_t IMAGE_WIDTH = 16;
constexpr int16_t IMAGE_HEIGHT = 16;
// A monochrome heart, row-major, most-significant bit first.
const uint8_t IMAGE[] PROGMEM = {
    0x00, 0x00, 0x1C, 0x38, 0x3E, 0x7C, 0x7F, 0xFE,
    0x7F, 0xFE, 0x7F, 0xFE, 0x3F, 0xFC, 0x1F, 0xF8,
    0x0F, 0xF0, 0x07, 0xE0, 0x03, 0xC0, 0x01, 0x80,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

void run() {
  setQuietDisplayTimer(true);
  Adafruit_GFX *screen = getDisplayGraphics();
  if (screen == nullptr) {
    REPORT_ERROR(ErrorCode::DisplayUnavailable);
    return;
  }
  screen->fillScreen(0);
  screen->drawBitmap((MONITOR_WIDTH - IMAGE_WIDTH) / 2,
                     (MONITOR_HEIGHT - IMAGE_HEIGHT) / 2,
                     IMAGE, IMAGE_WIDTH, IMAGE_HEIGHT, 1);

  if (!requestDisplayFrame()) {
    REPORT_ERROR(ErrorCode::DisplayRequest);
  }
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"image", CommandTarget::Display, run};
}  // namespace
