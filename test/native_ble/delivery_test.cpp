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
  SongInfoAssembly songAssembly; SongInfo song;
  const uint8_t title[] = {Config::SONG_INFO_VERSION, Config::SONG_TITLE_KIND, 7, 5, 0, 'H', 'e', 'l', 'l', 'o'};
  const uint8_t artist[] = {Config::SONG_INFO_VERSION, Config::SONG_ARTIST_KIND, 7, 2, 0, 'D', 'J'};
  assert(acceptSongInfoPacket(songAssembly, title, sizeof(title), song) == SongInfoResult::Pending);
  assert(acceptSongInfoPacket(songAssembly, artist, sizeof(artist), song) == SongInfoResult::Complete);
  assert(std::strcmp(song.title, "Hello") == 0 && std::strcmp(song.artist, "DJ") == 0);
  const uint8_t progress[] = {Config::SONG_INFO_VERSION, Config::SONG_PROGRESS_KIND, 7, 1, 0, 50};
  assert(acceptSongInfoPacket(songAssembly, progress, sizeof(progress), song) == SongInfoResult::Progress);
  assert(song.progressPercent == 50 && std::strcmp(song.title, "Hello") == 0);
  const uint8_t staleProgress[] = {Config::SONG_INFO_VERSION, Config::SONG_PROGRESS_KIND, 6, 1, 0, 70};
  assert(acceptSongInfoPacket(songAssembly, staleProgress, sizeof(staleProgress), song) == SongInfoResult::Pending);
  assert(acceptSongInfoPacket(songAssembly, title, sizeof(title), song) == SongInfoResult::Pending);
  const uint8_t clear[] = {Config::SONG_INFO_VERSION, Config::SONG_CLEAR_KIND, 8, 0, 0};
  assert(acceptSongInfoPacket(songAssembly, clear, sizeof(clear), song) == SongInfoResult::Complete);
  assert(song.title[0] == '\0' && song.artist[0] == '\0');
  assert(acceptSongInfoPacket(songAssembly, title, sizeof(title) - 1, song) == SongInfoResult::Pending);
  assert(acceptSongInfoPacket(songAssembly, title, sizeof(title), song) == SongInfoResult::Invalid);
  SongInfoAssembly longAssembly; SongInfo longSong;
  for (uint8_t offset = 0; offset < 0xFF; offset += 0x0F) {
    uint8_t packet[0x14] = {Config::SONG_INFO_VERSION, Config::SONG_TITLE_KIND, 9, 0xFF, offset};
    for (size_t i = 0; i < 0x0F; ++i) packet[0x05 + i] = 'X';
    assert(acceptSongInfoPacket(longAssembly, packet, sizeof(packet), longSong) == SongInfoResult::Pending);
  }
  const uint8_t emptyArtist[] = {Config::SONG_INFO_VERSION, Config::SONG_ARTIST_KIND, 9, 0, 0};
  assert(acceptSongInfoPacket(longAssembly, emptyArtist, sizeof(emptyArtist), longSong) == SongInfoResult::Complete);
  assert(std::strlen(longSong.title) == 0xFF);
  SongInfoAssembly chineseAssembly; SongInfo chineseSong;
  const uint8_t chineseTitle[] = {Config::SONG_INFO_VERSION, Config::SONG_TITLE_KIND,
      10, 6, 0, 0xE4, 0xB8, 0xAD, 0xE6, 0x96, 0x87};
  const uint8_t chineseArtist[] = {Config::SONG_INFO_VERSION, Config::SONG_ARTIST_KIND,
      10, 3, 0, 0xE5, 0x91, 0xA8};
  assert(acceptSongInfoPacket(chineseAssembly, chineseTitle, sizeof(chineseTitle), chineseSong) == SongInfoResult::Pending);
  assert(acceptSongInfoPacket(chineseAssembly, chineseArtist, sizeof(chineseArtist), chineseSong) == SongInfoResult::Complete);
  assert(std::strcmp(chineseSong.title, u8"中文") == 0 && std::strcmp(chineseSong.artist, u8"周") == 0);
  SongInfoAssembly invalidAssembly; SongInfo invalidSong;
  const uint8_t brokenTitle[] = {Config::SONG_INFO_VERSION, Config::SONG_TITLE_KIND,
      11, 2, 0, 0xE4, 0xB8};
  assert(acceptSongInfoPacket(invalidAssembly, brokenTitle, sizeof(brokenTitle), invalidSong) == SongInfoResult::Pending);
  const uint8_t emptyArtist2[] = {Config::SONG_INFO_VERSION, Config::SONG_ARTIST_KIND, 11, 0, 0};
  assert(acceptSongInfoPacket(invalidAssembly, emptyArtist2, sizeof(emptyArtist2), invalidSong) == SongInfoResult::Invalid);
  assert(parseLightCommand("brightness_medium") == LightCommand::Mid);
  assert(parseLightCommand("unknown") == LightCommand::None);
  assert(parseLightCommand(nullptr) == LightCommand::None);
  assert(std::strcmp(lightCommandName(LightCommand::White), "white_light") == 0);
}
