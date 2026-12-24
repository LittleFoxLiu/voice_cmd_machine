// Only normal, accepted recognition uses this fan-out. Raw tests stay OLED-only.
#include "control/command_handler.h"
#include "control/commands.h"
#include "bluetooth/light_protocol.h"
namespace {
void run(const char *label) {
  if (label == nullptr || label[0] == '\0') return;
  executeCommand("voice", label);
  if (Bluetooth::parseLightCommand(label) != Bluetooth::LightCommand::None) executeCommand("ble_light", label);
}
const CommandHandler handler("recognized", CommandTarget::RecognizedVoice, run);
} // namespace
