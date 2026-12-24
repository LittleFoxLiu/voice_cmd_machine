#include <Arduino.h>
#include "control/command_handler.h"
#include "bluetooth/ble_bridge.h"
namespace {
void run(const char *label) {
  if (!Bluetooth::queueLightCommand(label)) Serial.println("BLE: unsupported label or delivery paused.");
}
void status() { Bluetooth::reportStatus(); }
const CommandHandler direct("ble_light", CommandTarget::Bluetooth, run);
const CommandHandler info("ble_status", CommandTarget::Bluetooth, status);
#define LIGHT_COMMAND(NAME, LABEL) \
  void NAME() { run(LABEL); } \
  const CommandHandler NAME##Handler(LABEL, CommandTarget::Bluetooth, NAME);
LIGHT_COMMAND(lightOn, "light_on")
LIGHT_COMMAND(lightOff, "light_off")
LIGHT_COMMAND(red, "red_light")
LIGHT_COMMAND(green, "green_light")
LIGHT_COMMAND(blue, "blue_light")
LIGHT_COMMAND(evening, "evening_light")
LIGHT_COMMAND(music, "music_mode")
LIGHT_COMMAND(high, "brightness_high")
LIGHT_COMMAND(low, "brightness_low")
LIGHT_COMMAND(mid, "brightness_mid")
LIGHT_COMMAND(white, "white_light")
#undef LIGHT_COMMAND
} // namespace
