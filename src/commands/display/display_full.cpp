#include "control/command_handler.h"
#include "control/microphone_control.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <Adafruit_GFX.h>

#include "output/display_control.h"
#include "output/display_config.h"
#include "output/monitor.h"

namespace {
void run() {
  setQuietDisplayTimer(true);
  Adafruit_GFX *screen = getDisplayGraphics();
  constexpr uint8_t commands[] = {
      DisplayMode::NORMAL,
      DisplayMode::SET_CONTRAST, DisplayMode::MAX_CONTRAST,
      DisplayMode::ALL_PIXELS_ON,
      DisplayMode::POWER_ON,
  };
  if (screen == nullptr || !requestDisplayMode(commands, sizeof(commands))) {
    REPORT_ERROR(ErrorCode::DisplayRequest);
    return;
  }
  screen->fillScreen(1);  // Keep the local graphics buffer consistent.
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"full", CommandTarget::Display, run};
}  // namespace
