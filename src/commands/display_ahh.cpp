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

  constexpr char TEXT[] = "Ahh!!";
  constexpr uint8_t TEXT_SIZE = 0x02;
  constexpr int16_t TEXT_WIDTH = (sizeof(TEXT) - 1) * 0x06 * TEXT_SIZE;
  constexpr int16_t TEXT_HEIGHT = 0x08 * TEXT_SIZE;
  screen->fillScreen(0x00);
  screen->setFont(nullptr);
  screen->setTextSize(TEXT_SIZE);
  screen->setTextWrap(false);
  screen->setTextColor(0x01);
  screen->setCursor((MONITOR_WIDTH - TEXT_WIDTH) / 2,
                     (MONITOR_HEIGHT - TEXT_HEIGHT) / 2);
  screen->print(TEXT);

  const uint8_t pause[] = {0xAE};
  const uint8_t show[] = {0xA6, 0xA4, 0xAF};
  if (!sendDisplayCommands(pause, sizeof(pause)) || !uploadDisplayBuffer() ||
      !sendDisplayCommands(show, sizeof(show))) {
    Serial.println("Display: could not show Ahh!!.");
  }
}
const CommandHandler handler{"ahh", CommandTarget::Display, run};
}  // namespace
