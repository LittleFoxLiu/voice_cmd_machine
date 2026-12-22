#include "bluetooth/command_delivery.h"
#include "bluetooth/ble_config.h"
#include <cassert>
#include <cstring>
using namespace Bluetooth;
int main() {
  CommandDelivery d; const uint32_t wait = Config::COMMAND_SETTLE_MS;
  assert(!d.pending() && !d.ready(0));
  assert(d.submit(LightCommand::Red, 0)); auto first = d.generation();
  assert(!d.ready(wait - 1));
  assert(!d.submit(LightCommand::Red, wait / 2));
  assert(d.generation() == first && d.ready(wait));
  assert(d.submit(LightCommand::Green, wait));
  assert(d.generation() != first && !d.ready(wait * 2 - 1));
  assert(d.submit(LightCommand::Red, wait * 2));
  assert(!d.ready(wait * 3 - 1) && d.ready(wait * 3));
  assert(d.job().command == LightCommand::Red);
  assert(!d.submit(LightCommand::None, wait * 3));
  const auto generation = d.generation(); d.cancel();
  assert(!d.pending() && d.generation() != generation);
  d.submit(LightCommand::Off, 100);
  assert(!d.expired(100 + Config::COMMAND_MAX_AGE_MS));
  assert(d.expired(101 + Config::COMMAND_MAX_AGE_MS));
  assert(!d.ready(101 + Config::COMMAND_MAX_AGE_MS));
  d.cancel(); const uint32_t start = 0xFFFFFF80;
  d.submit(LightCommand::On, start);
  assert(!d.ready(start + wait - 1) && d.ready(start + wait));
  d.consumed(); assert(!d.pending());
  MusicSample sample;
  const uint8_t valid[] = {Config::MUSIC_VERSION, 5, 100};
  assert(parseMusicSample(valid, 3, sample) && sample.mode == 5 && sample.level == 100);
  assert(!parseMusicSample(nullptr, 3, sample));
  assert(!parseMusicSample(valid, 2, sample));
  const uint8_t badVersion[] = {2, 0, 1}, badMode[] = {1, 6, 1}, badLevel[] = {1, 0, 101};
  assert(!parseMusicSample(badVersion, 3, sample));
  assert(!parseMusicSample(badMode, 3, sample));
  assert(!parseMusicSample(badLevel, 3, sample));
  assert(parseLightCommand("brightness_medium") == LightCommand::Mid);
  assert(parseLightCommand("unknown") == LightCommand::None);
  assert(parseLightCommand(nullptr) == LightCommand::None);
  assert(std::strcmp(lightCommandName(LightCommand::White), "white_light") == 0);
}
