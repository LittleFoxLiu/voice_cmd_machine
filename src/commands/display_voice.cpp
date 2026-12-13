#include "commands/display_voice.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <string.h>

#include "commands.h"
#include "commands/command_handler.h"
#include "output/monitor.h"

namespace {
constexpr size_t MAX_PHRASE_LENGTH = 0x30;
char phrase[MAX_PHRASE_LENGTH + 1] = {};

void run() {
  Adafruit_GFX *screen = getDisplayGraphics();
  if (screen == nullptr) {
    Serial.println("Display: not initialized.");
    return;
  }
  screen->fillScreen(0x00);
  screen->setFont(nullptr);
  screen->setTextSize(0x01);
  screen->setTextColor(0x01);
  screen->setTextWrap(true);
  const int16_t width = static_cast<int16_t>(strlen(phrase) * 0x06);
  screen->setCursor(width <= MONITOR_WIDTH ? (MONITOR_WIDTH - width) / 2 : 0,
                    (MONITOR_HEIGHT - 0x08) / 2);
  screen->print(phrase);
  const uint8_t pause[] = {0xAE};
  const uint8_t show[] = {0xA6, 0xA4, 0xAF};
  if (!sendDisplayCommands(pause, sizeof(pause)) || !uploadDisplayBuffer() ||
      !sendDisplayCommands(show, sizeof(show))) {
    Serial.println("Display: could not show the voice command.");
  }
}
const CommandHandler handler{"voice", CommandTarget::Display, run};
}  // namespace

void showVoiceCommand(const char *label) {
  if (label == nullptr || label[0] == '\0') return;
  size_t i = 0;
  for (; i < MAX_PHRASE_LENGTH && label[i] != '\0'; ++i) {
    phrase[i] = label[i] == '_' ? ' ' : label[i];
  }
  phrase[i] = '\0';
  executeCommand("voice");
}
