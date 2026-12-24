#include "control/command_handler.h"
#include "control/microphone_control.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>

#include "output/display_control.h"
#include "output/monitor.h"

namespace {
void run() {
  setQuietDisplayTimer(true);
  Adafruit_GFX *screen = getDisplayGraphics();
  if (screen == nullptr) {
    Serial.println("Display: not initialized.");
    return;
  }

  constexpr int16_t GRID_SPACING = 16;
  screen->fillScreen(0);
  screen->drawRect(0, 0, MONITOR_WIDTH, MONITOR_HEIGHT, 1);
  for (int16_t x = GRID_SPACING; x < MONITOR_WIDTH; x += GRID_SPACING) {
    screen->drawFastVLine(x, 0, MONITOR_HEIGHT, 1);
  }
  for (int16_t y = GRID_SPACING; y < MONITOR_HEIGHT; y += GRID_SPACING) {
    screen->drawFastHLine(0, y, MONITOR_WIDTH, 1);
  }
  screen->drawPixel(8, 8, 1);
  screen->drawPixel(119, 8, 1);
  screen->drawPixel(8, 55, 1);
  screen->drawPixel(119, 55, 1);

  if (!requestDisplayFrame()) {
    Serial.println("Display: could not queue the pixel test.");
  }
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"grid", CommandTarget::Display, run};
}  // namespace
