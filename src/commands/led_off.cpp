#include "commands/command_handler.h"

#include <Arduino.h>

#include "output/led.h"

namespace {
void run() {
  const LEDHardware &led = getLEDHardware();
  digitalWrite(led.pin, led.offLevel);
}
}  // namespace

namespace CommandHandlers {
const CommandHandler ledOff = {"off", CommandTarget::LED, run, nullptr};
}  // namespace CommandHandlers
