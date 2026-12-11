#include "output/led.h"

#include <Arduino.h>

namespace {
// GPIO8 is active low: LOW lights the LED and HIGH turns it off.
constexpr LEDHardware HARDWARE = {8, LOW, HIGH};
}  // namespace

const LEDHardware &getLEDHardware() {
  return HARDWARE;
}

void initializeLED() {
  pinMode(HARDWARE.pin, OUTPUT);
  digitalWrite(HARDWARE.pin, HARDWARE.offLevel);
}
