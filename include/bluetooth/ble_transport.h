#pragma once
#include "bluetooth/command_delivery.h"
namespace Bluetooth {
struct TransportStatus {
  bool initialized = false, lightConnected = false, laptopConnected = false;
  uint32_t written = 0, failures = 0, invalidMusic = 0;
  uint8_t lastError = 0, musicLevel = 0;
};
bool startTransport();
void invalidateTransport(uint32_t generation);
bool publishCommand(const CommandJob &job);
// Main-loop only: copies the newest completed song update from the laptop link.
bool takeSongInfo(SongInfo &song);
bool takeSongProgress(uint8_t &percent);
TransportStatus transportStatus();
// Copies the latest level and timestamp under the laptop link lock.
bool transportMusicSample(MusicSample &sample, uint32_t &at);
} // namespace Bluetooth
