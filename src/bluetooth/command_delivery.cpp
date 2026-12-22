#include "bluetooth/command_delivery.h"
#include "bluetooth/ble_config.h"
namespace Bluetooth {
bool CommandDelivery::submit(LightCommand command, uint32_t now) {
  if (command == LightCommand::None) return false;
  freshAt_ = now;
  if (command_ == command) return false;
  command_ = command; beganAt_ = now;
  if (++generation_ == 0) ++generation_;
  return true;
}
void CommandDelivery::cancel() { command_ = LightCommand::None; if (++generation_ == 0) ++generation_; }
bool CommandDelivery::ready(uint32_t now) const { return pending() && !expired(now) && now - beganAt_ >= Config::COMMAND_SETTLE_MS; }
bool CommandDelivery::expired(uint32_t now) const { return pending() && now - freshAt_ > Config::COMMAND_MAX_AGE_MS; }
} // namespace Bluetooth
