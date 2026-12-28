#include "diagnostics/error_manager.h"

#include <Arduino.h>
#include "diagnostics/error_messages.h"
#include "output/log.h"

namespace Diagnostics {
namespace {
struct Counter {
  uint32_t occurrences, lastQueued;
};
Counter counters[static_cast<size_t>(ErrorCode::Count)] = {};
Event queue[Config::QUEUE_SIZE] = {};
Statistics stats = {};
uint8_t first = 0;
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

bool submit(const Event &event) {
  char line[SERIAL_TEXT_BYTES + 1];
  formatError(event, line, sizeof(line));
  return queueSerialText(line, SerialTextKind::Diagnostic);
}
}  // namespace

void reportError(Source source, ErrorCode code, int32_t driver, uint32_t value, uint32_t reference) {
  if (code >= ErrorCode::Count) return;
  Event event = {};
  event.at = millis();
  event.code = code;
  event.driver = driver;
  event.value = value;
  event.reference = reference;
#if DIAGNOSTICS_SOURCE
  event.source = source;
#else
  (void)source;
#endif
  portENTER_CRITICAL(&lock);
  Counter &counter = counters[static_cast<size_t>(code)];
  event.occurrences = ++counter.occurrences;
  stats.last = event;
  ++stats.total;
  // Rate limit by cause, even if a byte count or elapsed time changes.
  // Make a first event eligible even at boot. A full queue must not arm the limiter.
  if (event.occurrences == 1) counter.lastQueued = event.at - Config::REPEAT_MS;
  if (event.at - counter.lastQueued < Config::REPEAT_MS) {
    ++stats.suppressed;
  } else if (stats.pending == Config::QUEUE_SIZE) {
    ++stats.dropped;
  } else {
    queue[(first + stats.pending) % Config::QUEUE_SIZE] = event;
    ++stats.pending;
    counter.lastQueued = event.at;
  }
  portEXIT_CRITICAL(&lock);
}

Statistics statistics() {
  portENTER_CRITICAL(&lock);
  const Statistics copy = stats;
  portEXIT_CRITICAL(&lock);
  return copy;
}

void processErrors() {
  // Reserve space for regular producers. Never feed a queue failure back into itself.
  if (serialTraceFocused() || serialQueueStatus().pending >= SERIAL_TEXT_SLOTS - 1) return;
  Event event;
  portENTER_CRITICAL(&lock);
  const bool available = stats.pending != 0;
  if (available) {
    event = queue[first];
    first = (first + 1) % Config::QUEUE_SIZE;
    --stats.pending;
  }
  portEXIT_CRITICAL(&lock);
  if (available && !submit(event)) {
    portENTER_CRITICAL(&lock);
    ++stats.dropped;
    portEXIT_CRITICAL(&lock);
  }
}

void showStatus() {
  const Statistics s = statistics();
  queueSerialFormat(SerialTextKind::Diagnostic,
      "Errors total=%lu suppressed=%lu dropped=%lu pending=%u serialDrops=%lu\n",
      static_cast<unsigned long>(s.total), static_cast<unsigned long>(s.suppressed),
      static_cast<unsigned long>(s.dropped), static_cast<unsigned>(s.pending),
      static_cast<unsigned long>(serialQueueStatus().messageDrops));
}

void showLast() {
  const Statistics s = statistics();
  if (s.total) submit(s.last);
  else queueSerialText("No errors recorded.\n", SerialTextKind::Diagnostic);
}

void clearErrors() {
  portENTER_CRITICAL(&lock);
  stats = {};
  first = 0;
  for (auto &counter : counters) counter = {};
  portEXIT_CRITICAL(&lock);
  queueSerialText("Diagnostic history cleared.\n", SerialTextKind::Diagnostic);
}
}  // namespace Diagnostics
