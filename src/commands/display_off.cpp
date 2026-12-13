#include "control/command_handler.h"

#include <Arduino.h>

#include "control/display_control.h"
#include "output/monitor.h"

namespace {
void run() {
  const uint8_t commands[] = {0xAE};  // OLED display power off.
  if (!requestDisplayMode(commands, sizeof(commands))) {
    Serial.println("Display: could not turn off.");
  }
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"dark", CommandTarget::Display, run};
}  // namespace
