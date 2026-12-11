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

  constexpr char TEXT[] = "Hello World";
  constexpr int16_t TEXT_WIDTH = (sizeof(TEXT) - 1) * 6;
  screen->fillScreen(0);
  screen->setFont(nullptr);
  screen->setTextSize(1);
  screen->setTextWrap(false);
  screen->setTextColor(1);
  screen->setCursor((MONITOR_WIDTH - TEXT_WIDTH) / 2, (MONITOR_HEIGHT - 8) / 2);
  screen->print(TEXT);

  const uint8_t pause[] = {0xAE};                  // Hide incomplete frame writes.
  const uint8_t show[] = {0xA6, 0xA4, 0xAF};      // Normal image RAM mode, power on.
  if (!sendDisplayCommands(pause, sizeof(pause)) || !uploadDisplayBuffer() ||
      !sendDisplayCommands(show, sizeof(show))) {
    Serial.println("Display: could not show Hello World.");
  }
}
}  // namespace

namespace CommandHandlers {
const CommandHandler displayHello = {"hello", CommandTarget::Display, run, nullptr};
}  // namespace CommandHandlers
