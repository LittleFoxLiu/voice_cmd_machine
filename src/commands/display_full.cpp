#include "commands/command_handler.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>

#include "output/monitor.h"

namespace {
void run() {
  Adafruit_GFX *screen = getDisplayGraphics();
  // These OLED commands are shared by SSD1306 and SH1106 controllers.
  const uint8_t commands[] = {
      0xA6,        // Normal (not inverted) display.
      0x81, 0xFF,  // Maximum contrast/brightness.
      0xA5,        // Force every pixel on, bypassing image RAM.
      0xAF,        // Display power on.
  };
  if (screen == nullptr || !sendDisplayCommands(commands, sizeof(commands))) {
    Serial.println("Display: could not enable full brightness.");
    return;
  }
  screen->fillScreen(1);  // Keep the local graphics buffer consistent.
}
}  // namespace

namespace CommandHandlers {
const CommandHandler displayFull = {"full", CommandTarget::Display, run, nullptr};
}  // namespace CommandHandlers
