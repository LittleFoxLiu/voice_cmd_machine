#pragma once

#include <stdint.h>

struct LEDHardware {
  uint8_t pin;
  uint8_t onLevel;
  uint8_t offLevel;
};

const LEDHardware &getLEDHardware();
void initializeLED();
