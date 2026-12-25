#pragma once
#include <stddef.h>
#include <stdint.h>
namespace Bluetooth {
namespace Config {
constexpr char DEVICE_NAME[] = "VoiceCmd-ESP32";
constexpr char LIGHT_ADDRESS[] = "43:D7:7D:38:D0:39";
constexpr char CONTROL_UUID[] = "d44bc439-abfd-45a2-b575-925416129600";
constexpr char FEEDBACK_UUID[] = "d44bc439-abfd-45a2-b575-925416129601";
constexpr char PALETTE_UUID[] = "d44bc439-abfd-45a2-b575-92541612960a";
constexpr char RHYTHM_UUID[] = "d44bc439-abfd-45a2-b575-92541612960b";
constexpr char MUSIC_SERVICE_UUID[] = "67181a3d-4c0e-4fb0-83c0-2aef1b404000";
constexpr char MUSIC_INPUT_UUID[] = "67181a3d-4c0e-4fb0-83c0-2aef1b404001";
constexpr char SONG_INFO_UUID[] = "67181a3d-4c0e-4fb0-83c0-2aef1b404003";
constexpr char STATUS_UUID[] = "67181a3d-4c0e-4fb0-83c0-2aef1b404002";
constexpr uint32_t COMMAND_SETTLE_MS = 0x028A;  // 650 ms; evaluated separately from recognition blocking.
constexpr uint32_t COMMAND_MAX_AGE_MS = 0x1388; // Never replay an old voice intent after reconnect.
constexpr uint32_t MUSIC_MAX_AGE_MS = 0x01F4;
constexpr uint32_t MUSIC_INTERVAL_MS = 0x14;
constexpr uint32_t CONNECT_RETRY_MS = 0x1388;
constexpr uint32_t SCAN_TIME_MS = 0x0BB8;
constexpr uint32_t CONNECT_TIMEOUT_MS = 0x0BB8;
constexpr uint32_t ACK_TIMEOUT_MS = 0x0BB8;
constexpr uint32_t WORKER_STACK_BYTES = 0x1000;
constexpr size_t MAX_FRAME_BYTES = 0x14;
constexpr uint8_t MUSIC_VERSION = 0x01;  // Existing three-byte level packets.
constexpr uint8_t SONG_INFO_VERSION = 0x02;
constexpr uint8_t SONG_TITLE_KIND = 0x01;
constexpr uint8_t SONG_ARTIST_KIND = 0x02;
constexpr uint8_t SONG_CLEAR_KIND = 0x03;
constexpr uint8_t SONG_PROGRESS_KIND = 0x04;
constexpr uint8_t SONG_PROGRESS_UNKNOWN = 0xFF;
constexpr size_t SONG_INFO_FRAME_BYTES = 0x14;  // 20-byte ATT payload at MTU 23.
constexpr size_t SONG_INFO_HEADER_BYTES = 0x05;
constexpr size_t SONG_TITLE_BYTES = 0xFF;
constexpr size_t SONG_ARTIST_BYTES = 0xFF;
} // namespace Config
} // namespace Bluetooth
