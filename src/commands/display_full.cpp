#include "control/command_handler.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>

#include "control/display_control.h"
#include "output/monitor.h"

namespace {
void run() {
  Adafruit_GFX *screen = getDisplayGraphics();
  // SH1106 display mode, brightness, and power commands.
  const uint8_t commands[] = {
      0xA6,        // Normal (not inverted) display.
      0x81, 0xFF,  // Maximum contrast/brightness.
      0xA5,        // Force every pixel on, bypassing image RAM.
      0xAF,        // Display power on.
  };
  if (screen == nullptr || !requestDisplayMode(commands, sizeof(commands))) {
    Serial.println("Display: could not enable full brightness.");
    return;
  }
  screen->fillScreen(1);  // Keep the local graphics buffer consistent.
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"full", CommandTarget::Display, run};
}  // namespace
