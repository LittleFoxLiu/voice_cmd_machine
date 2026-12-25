#pragma once
#include <stddef.h>
#include <stdint.h>
#include "bluetooth/ble_transport.h"

namespace Bluetooth {
// Shared NimBLE lifecycle, mailbox and status live in ble_transport.cpp.
enum TransportError : uint8_t {
  Ok, Heap, Init, Worker, Scan, Connect, Discovery, Write,
  Acknowledgement, Crypto, Cancelled
};
void transportError(TransportError code);
void transportLastError(TransportError code);
void transportLightConnected(bool connected);
void transportLaptopConnected(bool connected);
void transportPacketWritten();
void transportInvalidMusic();
void transportMusicLevel(uint8_t level);
bool transportJobCurrent(const CommandJob &job);
bool takeTransportCommand(CommandJob &job);
bool transportCommandPending();
bool transportMusicSample(MusicSample &sample, uint32_t &at);
void transportPublishStatus(const Profile &desired, LightCommand command);

TransportError startLaptopLink();
void resetLaptopLink();
bool latestLaptopMusic(MusicSample &sample, uint32_t &at);
bool takeLaptopSong(SongInfo &song);
bool takeLaptopSongProgress(uint8_t &percent);
void laptopPublishStatus(uint8_t *bytes, size_t count, bool connected);

TransportError startLightBarLink();
// Called only if startup failed, before the radio worker can run.
void resetLightBarLink();
} // namespace Bluetooth
