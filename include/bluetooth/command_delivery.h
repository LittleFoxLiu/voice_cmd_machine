#pragma once
#include "bluetooth/light_protocol.h"
namespace Bluetooth {
struct CommandJob { LightCommand command = LightCommand::None; uint32_t generation = 0, confirmedAt = 0; };
// Main-loop owned. Same pending labels refresh freshness, never postpone maturity.
class CommandDelivery {
 public:
  bool submit(LightCommand command, uint32_t now);
  void cancel();
  bool ready(uint32_t now) const;
  bool expired(uint32_t now) const;
  bool pending() const { return command_ != LightCommand::None; }
  uint32_t generation() const { return generation_; }
  CommandJob job() const { return {command_, generation_, freshAt_}; }
  void consumed() { command_ = LightCommand::None; }
 private:
  LightCommand command_ = LightCommand::None;
  uint32_t beganAt_ = 0, freshAt_ = 0, generation_ = 0;
};
} // namespace Bluetooth
