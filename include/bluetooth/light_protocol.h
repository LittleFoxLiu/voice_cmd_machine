#pragma once
#include <stddef.h>
#include <stdint.h>
#include "bluetooth/ble_config.h"
namespace Bluetooth {
enum class LightCommand : uint8_t { On, Off, Red, Green, Blue, Evening, Music, High, Low, Mid, White, None = 0xFF };
enum class LightMode : uint8_t { Color, Motion, Music };
enum class Channel : uint8_t { Control, Palette, Rhythm };
enum class Reply : uint8_t { None, Multi, MultiMore, MultiComplete };
struct Profile {
  bool power = false;
  LightMode mode = LightMode::Color;
  uint8_t first[3] = {0xFF, 0xA8, 0x57};
  uint8_t second[3] = {0x64, 0x5F, 0xFF};
  uint8_t brightness = 0x50, effect = 0x01, speed = 0x32, musicMode = 0;
  bool reverse = false;
};
struct Packet {
  Channel channel = Channel::Control;
  Reply reply = Reply::None;
  bool encrypted = true;
  uint8_t size = 0x10;
  uint8_t bytes[0x14] = {};
};
struct Plan { Profile desired; Packet packets[0x06]; uint8_t count = 0; };
struct MusicSample { uint8_t mode = 0, level = 0; };
struct SongInfo {
  char title[Config::SONG_TITLE_BYTES + 1] = {};
  char artist[Config::SONG_ARTIST_BYTES + 1] = {};
  uint8_t progressPercent = Config::SONG_PROGRESS_UNKNOWN;
};
struct SongInfoAssembly {
  SongInfo value;
  uint8_t sequence = 0, titleTotal = 0, artistTotal = 0;
  uint8_t titleReceived = 0, artistReceived = 0;
  bool active = false, titleDone = false, artistDone = false, complete = false;
};
enum class SongInfoResult : uint8_t { Invalid, Pending, Complete, Progress };
LightCommand parseLightCommand(const char *label);
const char *lightCommandName(LightCommand command);
bool parseMusicSample(const uint8_t *bytes, size_t count, MusicSample &sample);
SongInfoResult acceptSongInfoPacket(SongInfoAssembly &assembly,
                                    const uint8_t *bytes, size_t count, SongInfo &completed);
bool makePlan(LightCommand command, const Profile &before, Plan &plan);
Packet rhythmPacket(uint8_t mode, uint8_t level);
Packet versionPacket(bool firmware);
const char *replyTag(Reply reply);
} // namespace Bluetooth
