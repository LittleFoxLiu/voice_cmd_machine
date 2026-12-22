#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// Main-loop only. The producer supplies the full text, including line endings.
constexpr size_t SERIAL_TEXT_SLOTS = 0x08;
constexpr size_t SERIAL_TEXT_BYTES = 0xE0;
// Diagnostics stay visible during a trace without counting as sequenced trace rows.
enum class SerialTextKind { Message, Trace, Diagnostic };

struct SerialQueueStatus {
  size_t pending = 0;
  size_t tracePending = 0;
  uint32_t messageDrops = 0;
  uint32_t traceShortWrites = 0;
};

void setSerialTraceFocus(bool active);
bool serialTraceFocused();
bool queueSerialText(const char *text, SerialTextKind kind = SerialTextKind::Message);
SerialQueueStatus serialQueueStatus();
void updateLog();

// Format at the call site. The queue owns a copy before this buffer expires.
template <typename... Args>
bool queueSerialFormat(SerialTextKind kind, const char *format, Args... args) {
  if (kind == SerialTextKind::Message && serialTraceFocused()) return false;
  char text[SERIAL_TEXT_BYTES + 1];
  const int length = snprintf(text, sizeof(text), format, args...);
  const bool fits = length > 0 && length <= static_cast<int>(SERIAL_TEXT_BYTES);
  return queueSerialText(fits ? text : nullptr, kind);
}

template <typename... Args>
bool queueSerialFormat(const char *format, Args... args) {
  return queueSerialFormat(SerialTextKind::Message, format, args...);
}
