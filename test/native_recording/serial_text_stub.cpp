// Isolated producer tests capture the supplied text without running USB transport.
// voice_log_command_test links the real queue and exercises transmission.
#include <Arduino.h>
#include "output/log.h"

SerialQueueStatus serialQueueStatus() { return {}; }
bool serialTraceFocused() { return false; }

bool queueSerialText(const char *text, SerialTextKind kind) {
  assert(text && kind != SerialTextKind::Trace);
  Serial.logs.emplace_back(text);
  return true;
}
