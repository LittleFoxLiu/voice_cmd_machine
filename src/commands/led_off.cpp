#include "commands/command_handler.h"

#include <Arduino.h>

#include "output/led.h"

namespace {
void run() {
  const LEDHardware &led = getLEDHardware();
  digitalWrite(led.pin, led.offLevel);
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"off", CommandTarget::LED, run};
}  // namespace
