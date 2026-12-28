#include "diagnostics/error_messages.h"
#include "diagnostics/error_manager.h"

#include <stdio.h>
#include <string.h>

namespace Diagnostics {
namespace {
struct Definition {
  uint16_t number;
  ErrorSeverity severity;
  const char *description;
  const char *details;
};
constexpr Definition definitions[] = {
#define DIAGNOSTIC(name, number, severity, text, details) {number, ErrorSeverity::severity, text, details},
#include "diagnostics/error_catalog.def"
#undef DIAGNOSTIC
};
static_assert(sizeof(definitions) / sizeof(Definition) == static_cast<size_t>(ErrorCode::Count));
constexpr const char *groups[] = {"", "MIC", "OLED", "VOICE", "BLE", "RECORD", "SYSTEM", "COMMAND"};
constexpr const char *levels[] = {"INFO", "WARN", "ERROR", "CRITICAL"};

#if DIAGNOSTICS_SOURCE
const char *basenameOf(const char *path) {
  const char *name = strrchr(path, '/');
  name = name ? name + 1 : path;
  const char *windows = strrchr(name, '\\');
  return windows ? windows + 1 : name;
}
#endif
}  // namespace

void formatError(const Event &e, char *line, size_t capacity) {
  const Definition &d = definitions[static_cast<size_t>(e.code)];
  char details[48] = {};
  if (d.details || e.value || e.reference) {
    snprintf(details, sizeof(details), " %s=%lu/%lu", d.details ? d.details : "values",
             static_cast<unsigned long>(e.value), static_cast<unsigned long>(e.reference));
  }
  // Bound every variable field so even maximum counters fit a single serial entry.
  snprintf(line, capacity, "[%s][%lu ms][%s][E%u] %.48s drv=%ld%s n=%lu"
#if DIAGNOSTICS_SOURCE
           " %.24s:%.26s:%u"
#endif
           "\n", levels[static_cast<size_t>(d.severity)], static_cast<unsigned long>(e.at),
           groups[d.number / 1000], static_cast<unsigned>(d.number), d.description,
           static_cast<long>(e.driver), details, static_cast<unsigned long>(e.occurrences)
#if DIAGNOSTICS_SOURCE
           , basenameOf(e.source.file), e.source.function, static_cast<unsigned>(e.source.line)
#endif
  );
}
}  // namespace Diagnostics
