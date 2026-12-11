#include "commands/command_handler.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>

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
  Adafruit_GFX *screen = getDisplayGraphics();
  if (screen == nullptr) {
    Serial.println("Display: not initialized.");
    return;
  }
  screen->fillScreen(0);
  screen->drawBitmap((MONITOR_WIDTH - IMAGE_WIDTH) / 2,
                     (MONITOR_HEIGHT - IMAGE_HEIGHT) / 2,
                     IMAGE, IMAGE_WIDTH, IMAGE_HEIGHT, 1);

  const uint8_t pause[] = {0xAE};
  const uint8_t show[] = {0xA6, 0xA4, 0xAF};
  if (!sendDisplayCommands(pause, sizeof(pause)) || !uploadDisplayBuffer() ||
      !sendDisplayCommands(show, sizeof(show))) {
    Serial.println("Display: bitmap test failed.");
  }
}
}  // namespace

namespace CommandHandlers {
const CommandHandler displayImage = {"image", CommandTarget::Display, run, nullptr};
}  // namespace CommandHandlers
