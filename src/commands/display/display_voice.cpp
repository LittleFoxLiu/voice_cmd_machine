#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <Adafruit_GFX.h>
#include <string.h>

#include "control/command_handler.h"
#include "control/microphone_control.h"
#include "output/display_control.h"
#include "output/monitor.h"

namespace {
constexpr size_t MAX_PHRASE_LENGTH = 0x30;

void run(const char *label) {
  if (label == nullptr || label[0] == '\0') return;
  char phrase[MAX_PHRASE_LENGTH + 1];
  size_t i = 0;
  for (; i < MAX_PHRASE_LENGTH && label[i] != '\0'; ++i) {
    phrase[i] = label[i] == '_' ? ' ' : label[i];
  }
  phrase[i] = '\0';
  // Accepted voice activity resets quiet tracking even if the OLED is unavailable.
  setQuietDisplayTimer(true);
  Adafruit_GFX *screen = getDisplayGraphics();
  if (screen == nullptr) {
    REPORT_ERROR(ErrorCode::DisplayUnavailable);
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
  if (!requestDisplayFrame()) {
    REPORT_ERROR(ErrorCode::DisplayRequest);
  }
}
const CommandHandler handler{"voice", CommandTarget::Display, run};
}  // namespace
