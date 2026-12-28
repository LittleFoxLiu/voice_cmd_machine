#include "animations/song.h"
#include "bluetooth/ble_config.h"
#include "control/command_handler.h"
#include "control/microphone_control.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <string.h>

namespace {
void copyField(char *target, size_t capacity, const char *source, char stop) {
  size_t count = 0;
  if (source) while (source[count] && source[count] != stop && count + 1 < capacity) {
    const unsigned char value = static_cast<unsigned char>(source[count]);
    target[count] = value >= 0x20 && value != 0x7F ? source[count] : '?';
    ++count;
  }
  while (count && target[count - 1] == ' ') --count;
  target[count] = '\0';
}
void showSong(const char *information) {
  char title[Bluetooth::Config::SONG_TITLE_BYTES + 1];
  char artist[Bluetooth::Config::SONG_ARTIST_BYTES + 1];
  copyField(title, sizeof(title), information, '|');
  const char *separator = information ? strchr(information, '|') : nullptr;
  copyField(artist, sizeof(artist), separator ? separator + 1 : nullptr, '\0');
  setQuietDisplayTimer(title[0] == '\0');
  if (!SongAnimation::start(title, artist))
    REPORT_ERROR(ErrorCode::DisplayRequest);
}
void receiveProgress(const char *value) {
  if (!value || !value[0]) return;
  unsigned parsed = 0;
  size_t length = 0;
  for (; value[length]; ++length) {
    if (length >= 0x03 || value[length] < '0' || value[length] > '9') return;
    parsed = parsed * 0x0A + static_cast<unsigned>(value[length] - '0');
  }
  if (parsed > 0x64 && parsed != Bluetooth::Config::SONG_PROGRESS_UNKNOWN) return;
  SongAnimation::setProgress(static_cast<uint8_t>(parsed));
}
// A later Display command replaces this update callback, stopping the marquee.
const CommandHandler songHandler{"song", CommandTarget::Display, showSong, SongAnimation::update};
// Progress data never replaces the currently active Display command.
const CommandHandler progressHandler{"songprogress", CommandTarget::DisplayData, receiveProgress};
}  // namespace
