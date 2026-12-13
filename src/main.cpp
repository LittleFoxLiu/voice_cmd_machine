#include <Arduino.h>

#include "control/flow_control.h"

void setup() {
  initializeFlowControl();
}

void loop() {
  updateFlowControl();
}
