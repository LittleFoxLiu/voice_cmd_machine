#include "commands/command_handler.h"

#include <Arduino.h>

#include "output/led.h"

namespace {
constexpr unsigned long BLINK_INTERVAL_MS = 200;
unsigned long lastBlinkTime = 0;
bool ledIsOn = false;

void run() {
  const LEDHardware &led = getLEDHardware();
  ledIsOn = true;
  digitalWrite(led.pin, led.onLevel);
  lastBlinkTime = millis();
}

void update() {
  const unsigned long now = millis();
  if (now - lastBlinkTime >= BLINK_INTERVAL_MS) {
    const LEDHardware &led = getLEDHardware();
    ledIsOn = !ledIsOn;
    digitalWrite(led.pin, ledIsOn ? led.onLevel : led.offLevel);
    lastBlinkTime = now;
  }
}
// Automatically registered; no central declaration or list entry is needed.
const CommandHandler handler{"on", CommandTarget::LED, run, update};
}  // namespace
