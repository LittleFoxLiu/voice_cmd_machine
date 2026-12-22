#include <Arduino.h>
#include <cassert>
#include <string>
#include <vector>
#include "bluetooth/ble_bridge.h"
#include "bluetooth/ble_transport.h"
#include "bluetooth/ble_config.h"
#include "control/command_handler.h"
#include "control/commands.h"
RecordingMockSerial Serial;
unsigned long now = 0;
unsigned long millis() { return now; }
bool recording_binary_frame_active() { return false; }
namespace {
std::vector<std::string> shown;
std::vector<Bluetooth::CommandJob> sent;
uint32_t activeGeneration = 0;
bool connected = false;
unsigned invalidated = 0;
void show(const char *label) { shown.emplace_back(label); }
const CommandHandler oled("voice", CommandTarget::Display, show);
}
namespace Bluetooth {
bool startTransport() { return true; }
void invalidateTransport(uint32_t g) { activeGeneration = g; ++invalidated; }
bool publishCommand(const CommandJob &job) {
  assert(job.generation == activeGeneration);
  if (!connected) return false;
  sent.push_back(job); return true;
}
TransportStatus transportStatus() { TransportStatus s; s.initialized = true; s.lightConnected = connected; return s; }
}
int main() {
  using namespace Bluetooth;
  assert(initialize());
  // Raw OLED output, including the manual-test path, never queues a light action.
  executeCommand("voice", "red_light");
  now = Config::COMMAND_SETTLE_MS * 2; update(); assert(sent.empty());
  // Only confirmed fan-out adds BLE. OLED remains immediate and independent.
  executeCommand("recognized", "red_light"); assert(shown.back() == "red_light");
  const auto submitted = now; const auto count = invalidated;
  now += Config::COMMAND_SETTLE_MS / 2; executeCommand("recognized", "red_light");
  assert(invalidated == count); // Identical pending result does not starve delivery.
  connected = true;
  now = submitted + Config::COMMAND_SETTLE_MS - 1; update(); assert(sent.empty());
  ++now; update(); assert(sent.size() == 1 && sent.back().command == LightCommand::Red);
  executeCommand("recognized", "green_light");
  now += Config::COMMAND_SETTLE_MS / 2; executeCommand("recognized", "light_off");
  now += Config::COMMAND_SETTLE_MS / 2; update(); assert(sent.size() == 1);
  now += Config::COMMAND_SETTLE_MS; update(); assert(sent.size() == 2 && sent.back().command == LightCommand::Off);
  // A command with no matching BLE action must retain the old OLED behavior.
  executeCommand("recognized", "future_custom_label"); assert(shown.back() == "future_custom_label");
  now += Config::COMMAND_SETTLE_MS; update(); assert(sent.size() == 2);
  // Recording/test transitions invalidate even work already handed to transport.
  executeCommand("recognized", "blue_light"); const auto before = invalidated;
  update(false); assert(invalidated == before + 1);
  now += Config::COMMAND_SETTLE_MS; update(false); assert(sent.size() == 2);
  update(true); assert(sent.size() == 2);
  // Disconnection preserves only a fresh latest intent; expired work is canceled.
  connected = false; executeCommand("light_on");
  now += Config::COMMAND_MAX_AGE_MS + 1; update();
  connected = true; update(); assert(sent.size() == 2);
  executeCommand("light_on"); now += Config::COMMAND_SETTLE_MS; update();
  assert(sent.size() == 3 && sent.back().command == LightCommand::On);
  executeCommand("ble_status"); assert(!Serial.logs.empty());
}
