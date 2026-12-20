// Generic bounded text logging; independent of voice recognition and commands.
#include "output/log.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "voice/recording.h"

namespace {
constexpr size_t LOG_QUEUE_SIZE = 0x08;
constexpr size_t LOG_MESSAGE_BYTES = 0xC0;
constexpr size_t LOG_LINE_BYTES = 0x0100;
constexpr size_t LOG_TX_RESERVE = 0x20;
struct LogEntry { char information[LOG_MESSAGE_BYTES]; uint32_t sequence; };
LogEntry entries[LOG_QUEUE_SIZE] = {};
size_t first = 0, pending = 0;
uint32_t received = 0, emitted = 0, dropped = 0, shortWrites = 0;
bool collecting = false, sessionOpen = false, beginPending = false;
char line[LOG_LINE_BYTES];

bool sendLine(int length) {
  if (length <= 0 || static_cast<size_t>(length) >= sizeof(line)) { ++dropped; return true; }
  // Only a complete line is attempted on this main-loop pass. Leave TX headroom.
  if (Serial.availableForWrite() < length + static_cast<int>(LOG_TX_RESERVE)) return false;
  if (Serial.write(reinterpret_cast<const uint8_t *>(line), length) != static_cast<size_t>(length)) ++shortWrites;
  return true;
}
}  // namespace

bool startLog() {
  if (recording_binary_frame_active()) return false;
  if (sessionOpen) { Serial.println("LOG_ERROR,already_active"); return false; }
  if (recording_is_busy()) { Serial.println("LOG_ERROR,recording_busy"); return false; }
  first = pending = 0;
  received = emitted = dropped = shortWrites = 0;
  collecting = sessionOpen = beginPending = true;
  return true;
}

bool writeLog(const char *information) {
  if (!collecting || !information) return false;
  ++received;
  const size_t length = strnlen(information, LOG_MESSAGE_BYTES);
  if (length == 0 || length >= LOG_MESSAGE_BYTES || strchr(information, '\n') ||
      strchr(information, '\r') || pending == LOG_QUEUE_SIZE) { ++dropped; return false; }
  LogEntry &entry = entries[(first + pending) % LOG_QUEUE_SIZE];
  memcpy(entry.information, information, length + 1);
  entry.sequence = received;
  ++pending;
  return true;
}

void stopLog() { collecting = false; }

void updateLog() {
  if (!sessionOpen || recording_is_busy()) return;
  int length = 0;
  if (beginPending) {
    length = snprintf(line, sizeof(line), "\nLOG_BEGIN,1\n");
    if (sendLine(length)) beginPending = false;
    return;
  }
  if (pending) {
    const LogEntry &entry = entries[first];
    length = snprintf(line, sizeof(line), "LOG,%lu,%s\n",
        static_cast<unsigned long>(entry.sequence), entry.information);
    if (sendLine(length)) { first = (first + 1) % LOG_QUEUE_SIZE; --pending; ++emitted; }
    return;
  }
  if (!collecting) {
    length = snprintf(line, sizeof(line), "LOG_END,received=%lu,emitted=%lu,dropped=%lu,short_writes=%lu\n",
        static_cast<unsigned long>(received), static_cast<unsigned long>(emitted),
        static_cast<unsigned long>(dropped), static_cast<unsigned long>(shortWrites));
    if (sendLine(length)) sessionOpen = false;
  }
}

void reportLogStatus() {
  if (recording_is_busy()) return;
  Serial.printf("LOG_STATUS,collecting=%u,pending=%u,received=%lu,dropped=%lu\n",
      collecting ? 1u : 0u, static_cast<unsigned>(pending),
      static_cast<unsigned long>(received), static_cast<unsigned long>(dropped));
}
