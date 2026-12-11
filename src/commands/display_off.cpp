#include "commands/command_handler.h"

#include <Arduino.h>

#include "output/monitor.h"

namespace {
void run() {
  const uint8_t commands[] = {0xAE};  // OLED display power off.
  if (!sendDisplayCommands(commands, sizeof(commands))) {
    Serial.println("Display: could not turn off.");
  }
}
}  // namespace

namespace CommandHandlers {
const CommandHandler displayOff = {"dark", CommandTarget::Display, run, nullptr};
}  // namespace CommandHandlers
