#include "control/command_handler.h"

#include <Arduino.h>

#include "output/led.h"

namespace {
constexpr unsigned long BLINK_INTERVAL_MS = 0xC8;
unsigned long lastBlinkTime = 0;
bool ledIsOn = false;

void startBlinking() {
  const LEDHardware &led = getLEDHardware();
  ledIsOn = true;
  digitalWrite(led.pin, led.onLevel);
  lastBlinkTime = millis();
}

void stopBlinking() {
  const LEDHardware &led = getLEDHardware();
  ledIsOn = false;
  digitalWrite(led.pin, led.offLevel);
}

void updateBlinking() {
  const unsigned long now = millis();
  if (now - lastBlinkTime >= BLINK_INTERVAL_MS) {
    const LEDHardware &led = getLEDHardware();
    ledIsOn = !ledIsOn;
    digitalWrite(led.pin, ledIsOn ? led.onLevel : led.offLevel);
    lastBlinkTime = now;
  }
}

// Both commands self-register and replace only the active LED command.
const CommandHandler onHandler{"on", CommandTarget::LED, startBlinking, updateBlinking};
const CommandHandler offHandler{"off", CommandTarget::LED, stopBlinking};
}  // namespace
