#include "control/command_handler.h"

#include <Arduino.h>

#include "output/led.h"

namespace {
void turnOn() {
  const LEDHardware &led = getLEDHardware();
  digitalWrite(led.pin, led.onLevel);
}

void turnOff() {
  const LEDHardware &led = getLEDHardware();
  digitalWrite(led.pin, led.offLevel);
}

// Both commands are one-shot actions; no periodic LED updates are registered.
const CommandHandler onHandler{"on", CommandTarget::LED, turnOn};
const CommandHandler offHandler{"off", CommandTarget::LED, turnOff};
}  // namespace
