#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// VCREC1 wire format is shared with voice_recog/protocol.py. No native structs
// are sent: every integer is explicitly encoded little-endian.
namespace RecordingProtocol {
constexpr uint8_t MAGIC[] = {'V', 'C', 'R', 'E', 'C', '1', '\r', '\n'};
constexpr uint8_t VERSION = 0x01;
enum PacketType : uint8_t { Begin = 0x01, Pcm = 0x02, End = 0x03, Error = 0x04 };
constexpr size_t HEADER_BYTES = 0x18;
constexpr size_t MAX_PAYLOAD_BYTES = 0x0400;
constexpr size_t MAX_PACKET_BYTES = HEADER_BYTES + MAX_PAYLOAD_BYTES;
constexpr uint32_t CRC_INITIAL = 0xFFFFFFFF;
constexpr uint32_t CRC_POLYNOMIAL = 0xEDB88320;

inline uint32_t crc_update(uint32_t state, const uint8_t *data, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    state ^= data[i];
    for (uint8_t bit = 0; bit < 0x08; ++bit) {
      state = (state >> 1) ^ ((state & 0x01) ? CRC_POLYNOMIAL : 0);
    }
  }
  return state;
}
inline uint32_t crc32(const uint8_t *data, size_t count) {
  return crc_update(CRC_INITIAL, data, count) ^ CRC_INITIAL;
}
inline void put_u16(uint8_t *out, uint16_t value) {
  out[0] = static_cast<uint8_t>(value);
  out[1] = static_cast<uint8_t>(value >> 0x08);
}
inline void put_u32(uint8_t *out, uint32_t value) {
  for (uint8_t i = 0; i < 0x04; ++i) out[i] = static_cast<uint8_t>(value >> (i * 0x08));
}
inline size_t encode_packet(PacketType type, uint32_t recordingId, uint32_t sequence,
                            const uint8_t *payload, size_t count,
                            uint8_t *out, size_t capacity) {
  if (out == nullptr || count > MAX_PAYLOAD_BYTES || capacity < HEADER_BYTES + count ||
      (count > 0 && payload == nullptr) || type < Begin || type > Error) return 0;
  memcpy(out, MAGIC, sizeof(MAGIC));
  out[0x08] = VERSION;
  out[0x09] = type;
  put_u16(out + 0x0A, static_cast<uint16_t>(count));
  put_u32(out + 0x0C, recordingId);
  put_u32(out + 0x10, sequence);
  if (count > 0) memcpy(out + HEADER_BYTES, payload, count);
  uint32_t checksum = crc_update(CRC_INITIAL, out + 0x08, 0x0C);
  checksum = crc_update(checksum, out + HEADER_BYTES, count) ^ CRC_INITIAL;
  put_u32(out + 0x14, checksum);
  return HEADER_BYTES + count;
}
}
