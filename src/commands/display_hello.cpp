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

  constexpr char TEXT[] = "Hello World";
  constexpr int16_t TEXT_WIDTH = (sizeof(TEXT) - 1) * 6;
  screen->fillScreen(0);
  screen->setFont(nullptr);
  screen->setTextSize(1);
  screen->setTextWrap(false);
  screen->setTextColor(1);
  screen->setCursor((MONITOR_WIDTH - TEXT_WIDTH) / 2, (MONITOR_HEIGHT - 8) / 2);
  screen->print(TEXT);

  if (!requestDisplayFrame()) {
    Serial.println("Display: could not queue Hello World.");
  }
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"hello", CommandTarget::Display, run};
}  // namespace
