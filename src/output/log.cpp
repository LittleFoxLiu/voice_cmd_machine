// Bounded serial text transport. Producers own all wording and trace framing.
#include "output/log.h"

#include <Arduino.h>
#include <string.h>

#include "voice/recording.h"

namespace {
constexpr size_t TX_RESERVE = 0x20;
static_assert(SERIAL_TEXT_BYTES + TX_RESERVE <= 0x100, "Line must fit the USB TX ring");
struct Entry {
  char bytes[SERIAL_TEXT_BYTES];
  uint8_t length;
  bool trace;
};
Entry entries[SERIAL_TEXT_SLOTS] = {};
size_t first = 0;
size_t sent = 0;
SerialQueueStatus status;
bool traceFocused = false;
}  // namespace

void setSerialTraceFocus(bool active) { traceFocused = active; }
bool serialTraceFocused() { return traceFocused; }

bool queueSerialText(const char *text, SerialTextKind kind) {
  // Filter before queue accounting. Earlier entries still drain before LOG_BEGIN.
  if (kind == SerialTextKind::Message && traceFocused) return false;
  const bool trace = kind == SerialTextKind::Trace;
  const size_t length = text ? strnlen(text, SERIAL_TEXT_BYTES + 1) : 0;
  if (!length || length > SERIAL_TEXT_BYTES || status.pending == SERIAL_TEXT_SLOTS) {
    if (!trace) ++status.messageDrops;
    return false;
  }
  Entry &entry = entries[(first + status.pending) % SERIAL_TEXT_SLOTS];
  memcpy(entry.bytes, text, length);
  entry.length = static_cast<uint8_t>(length);
  entry.trace = trace;
  ++status.pending;
  if (trace) ++status.tracePending;
  return true;
}

SerialQueueStatus serialQueueStatus() { return status; }

void updateLog() {
  if (!status.pending || recording_is_busy() || recording_binary_frame_active()) return;
  const Entry &entry = entries[first];
  const size_t remaining = entry.length - sent;
  if (Serial.availableForWrite() < static_cast<int>(remaining + TX_RESERVE)) return;

  // One attempt per pass. A short write leaves only the unsent suffix for later.
  const size_t written = Serial.write(
      reinterpret_cast<const uint8_t *>(entry.bytes + sent), remaining);
  if (written < remaining) {
    sent += written;
    if (entry.trace) ++status.traceShortWrites;
    return;
  }
  sent = 0;
  if (entry.trace) --status.tracePending;
  first = (first + 1) % SERIAL_TEXT_SLOTS;
  --status.pending;
}
