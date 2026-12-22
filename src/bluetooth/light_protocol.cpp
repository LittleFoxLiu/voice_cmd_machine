#include "bluetooth/light_protocol.h"
#include "bluetooth/ble_config.h"
#include <string.h>
namespace Bluetooth {
namespace {
constexpr const char *NAMES[] = {"light_on", "light_off", "red_light", "green_light", "blue_light", "evening_light", "music_mode", "brightness_high", "brightness_low", "brightness_mid", "white_light"};
Packet tagged(const char *tag, uint8_t length) {
  Packet p; p.bytes[0] = length; memcpy(p.bytes + 1, tag, strlen(tag)); return p;
}
Packet powerPacket(bool on) { Packet p = tagged("TURN", 0x05); p.bytes[5] = on ? 1 : 0; return p; }
Packet stopPacket() { return tagged("STOPR", 0x05); }
Packet colorPacket(const Profile &p) {
  Packet out = tagged("SGLS", 0x0E);
  out.bytes[5] = p.mode == LightMode::Motion ? p.effect : 0;
  out.bytes[6] = p.reverse ? 1 : 0; out.bytes[7] = 0x64; out.bytes[8] = p.speed;
  for (size_t i = 0; i < 3; ++i) {
    out.bytes[9 + i] = static_cast<uint16_t>(p.first[i]) * p.brightness / 0x64;
    out.bytes[12 + i] = static_cast<uint16_t>(p.second[i]) * p.brightness / 0x64;
  }
  return out;
}
void color(Profile &p, uint8_t r, uint8_t g, uint8_t b) { p.mode = LightMode::Color; p.first[0] = r; p.first[1] = g; p.first[2] = b; }
void gradient(Plan &plan) {
  const Profile &p = plan.desired;
  Packet header = tagged("MULT", 0x09);
  header.bytes[7] = 0x64; header.bytes[8] = 0x50; header.bytes[9] = 0x07; header.reply = Reply::Multi;
  plan.packets[plan.count++] = header;
  uint8_t rgb[0x15];
  for (size_t step = 0; step < 7; ++step) {
    const size_t index = p.reverse ? 6 - step : step;
    for (size_t c = 0; c < 3; ++c) {
      const unsigned value = (p.first[c] * (6 - index) + p.second[c] * index + 3) / 6;
      rgb[step * 3 + c] = value * p.brightness / 0x64;
    }
  }
  for (size_t offset = 0, index = 0; offset < sizeof(rgb); offset += 0x12, ++index) {
    Packet part; part.channel = Channel::Palette; part.encrypted = false; part.size = 0x14;
    const size_t count = sizeof(rgb) - offset < 0x12 ? sizeof(rgb) - offset : 0x12;
    part.bytes[0] = count + 1; part.bytes[1] = index; memcpy(part.bytes + 2, rgb + offset, count);
    part.reply = offset + count == sizeof(rgb) ? Reply::MultiComplete : Reply::MultiMore;
    plan.packets[plan.count++] = part;
  }
}
} // namespace
LightCommand parseLightCommand(const char *label) {
  if (label == nullptr) return LightCommand::None;
  if (strcmp(label, "brightness_medium") == 0) return LightCommand::Mid;
  for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); ++i) if (strcmp(label, NAMES[i]) == 0) return static_cast<LightCommand>(i);
  return LightCommand::None;
}
const char *lightCommandName(LightCommand command) {
  const size_t i = static_cast<size_t>(command); return i < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[i] : "none";
}
bool parseMusicSample(const uint8_t *bytes, size_t count, MusicSample &sample) {
  if (!bytes || count != 3 || bytes[0] != Config::MUSIC_VERSION || bytes[1] > 5 || bytes[2] > 0x64) return false;
  sample = {bytes[1], bytes[2]}; return true;
}
Packet rhythmPacket(uint8_t mode, uint8_t level) {
  Packet p; p.channel = Channel::Rhythm; p.bytes[0] = 2; p.bytes[1] = mode; p.bytes[2] = level ? level : 1; return p;
}
Packet versionPacket(bool firmware) { Packet p = tagged("VE", 3); p.bytes[3] = firmware ? 1 : 0; return p; }
const char *replyTag(Reply reply) {
  switch (reply) { case Reply::Multi: return "MULTOK"; case Reply::MultiMore: return "MULTREOK"; case Reply::MultiComplete: return "MULTCPOK"; default: return nullptr; }
}
bool makePlan(LightCommand command, const Profile &before, Plan &plan) {
  plan = {}; plan.desired = before; Profile &p = plan.desired;
  switch (command) {
    case LightCommand::On: p.power = true; break;
    case LightCommand::Off: p.power = false; break;
    // Snapshot of matching saved presets in light_control; no runtime coupling.
    case LightCommand::Red: color(p, 0xFF, 0, 0x88); p.power = true; p.brightness = 0x32; break;
    case LightCommand::Green: color(p, 0, 0x94, 0); p.brightness = 0x32; break;
    case LightCommand::Blue: color(p, 0, 0x76, 0xF5); p.power = true; p.brightness = 0x32; break;
    case LightCommand::White: color(p, 0xFF, 0xFF, 0xFF); break;
    case LightCommand::Evening:
      p.mode = LightMode::Motion; p.power = true; p.brightness = 0x32;
      p.first[0] = 0xC2; p.first[1] = 0x3D; p.first[2] = 0xFF;
      p.second[0] = 0; p.second[1] = 0xFF; p.second[2] = 0xEE;
      p.effect = 7; p.speed = 0x24; p.reverse = false; break;
    case LightCommand::Music: p.mode = LightMode::Music; p.musicMode = 0; break;
    case LightCommand::High: p.brightness = 0x64; break;
    case LightCommand::Low: p.brightness = 0x0F; break;
    case LightCommand::Mid: p.brightness = 0x23; break;
    default: return false;
  }
  if (before.power && before.mode == LightMode::Music && (!p.power || p.mode != LightMode::Music)) plan.packets[plan.count++] = stopPacket();
  if (!p.power) {
    if (command == LightCommand::Off) plan.packets[plan.count++] = powerPacket(false);
    return true; // Preserve the reference's save-while-off behavior.
  }
  if (p.mode == LightMode::Music) {
    if (!before.power || before.mode != LightMode::Music || before.musicMode != p.musicMode) plan.packets[plan.count++] = rhythmPacket(p.musicMode, 1);
  } else if (p.mode == LightMode::Motion && p.effect == 7) gradient(plan);
  else plan.packets[plan.count++] = colorPacket(p);
  if (!before.power) plan.packets[plan.count++] = powerPacket(true);
  return true;
}
} // namespace Bluetooth
