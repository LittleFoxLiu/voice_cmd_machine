#include "bluetooth/ble_bridge.h"
#include "bluetooth/ble_transport.h"
#include "bluetooth/ble_config.h"
#include "control/commands.h"
#include <stdio.h>
#include <Arduino.h>
#include "output/log.h"
namespace Bluetooth {
namespace { CommandDelivery delivery; bool paused = false; }
bool initialize() { return startTransport(); }
bool queueLightCommand(const char *label) {
  const LightCommand command = parseLightCommand(label);
  if (paused || command == LightCommand::None) return false;
  if (delivery.submit(command, millis())) invalidateTransport(delivery.generation());
  return true;
}
void update(bool allowVoiceDelivery) {
  if (!allowVoiceDelivery) {
    if (!paused) { delivery.cancel(); invalidateTransport(delivery.generation()); }
    paused = true; return;
  }
  paused = false;
  if (delivery.expired(millis())) { delivery.cancel(); invalidateTransport(delivery.generation()); }
  if (delivery.ready(millis()) && publishCommand(delivery.job())) delivery.consumed();
  SongInfo song;
  if (takeSongInfo(song)) {
    if (song.title[0] == '\0') executeCommand("song");
    else {
      char information[Config::SONG_TITLE_BYTES + Config::SONG_ARTIST_BYTES + 2];
      snprintf(information, sizeof(information), "%s|%s", song.title, song.artist);
      executeCommand("song", information);
    }
  }
  uint8_t progress;
  if (takeSongProgress(progress)) {
    char value[4];
    snprintf(value, sizeof(value), "%u", static_cast<unsigned>(progress));
    executeCommand("songprogress", value);
  }
}
void reportStatus() {
  const auto s = transportStatus();
  queueSerialFormat("BLE: enabled=%u light=%u laptop=%u pending=%u settle=%lu ms written=%lu failed=%lu invalid_music=%lu error=%u.\n",
      s.initialized ? 1u : 0u, s.lightConnected ? 1u : 0u, s.laptopConnected ? 1u : 0u, delivery.pending() ? 1u : 0u,
      static_cast<unsigned long>(Config::COMMAND_SETTLE_MS), static_cast<unsigned long>(s.written),
      static_cast<unsigned long>(s.failures), static_cast<unsigned long>(s.invalidMusic), static_cast<unsigned>(s.lastError));
}
} // namespace Bluetooth
