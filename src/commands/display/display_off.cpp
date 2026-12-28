#include "control/command_handler.h"
#include "control/microphone_control.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"

#include "output/display_control.h"
#include "output/display_config.h"

namespace {
void run() {
  setQuietDisplayTimer(false);
  constexpr uint8_t commands[] = {DisplayMode::POWER_OFF};
  if (!requestDisplayMode(commands, sizeof(commands))) {
    REPORT_ERROR(ErrorCode::DisplayRequest);
  }
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"dark", CommandTarget::Display, run};
}  // namespace
