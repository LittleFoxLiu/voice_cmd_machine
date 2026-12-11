#include "commands/command_handler.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>

#include "output/monitor.h"

namespace {
void run() {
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

  const uint8_t pause[] = {0xAE};
  const uint8_t show[] = {0xA6, 0xA4, 0xAF};
  if (!sendDisplayCommands(pause, sizeof(pause)) || !uploadDisplayBuffer() ||
      !sendDisplayCommands(show, sizeof(show))) {
    Serial.println("Display: pixel test failed.");
  }
}
}  // namespace

namespace CommandHandlers {
const CommandHandler displayGrid = {"grid", CommandTarget::Display, run, nullptr};
}  // namespace CommandHandlers
