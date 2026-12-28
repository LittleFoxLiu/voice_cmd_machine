#pragma once
#include "diagnostics/diagnostics_config.h"
#include "diagnostics/error_codes.h"

namespace Diagnostics {
struct Source {
#if DIAGNOSTICS_SOURCE
  const char *file;
  const char *function;
  uint16_t line;
#endif
};

struct Event {
  uint32_t at, occurrences;
  int32_t driver;
  uint32_t value, reference;
  ErrorCode code;
#if DIAGNOSTICS_SOURCE
  Source source;
#endif
};

struct Statistics {
  uint32_t total, suppressed, dropped;
  uint8_t pending;
  Event last;
};

// Task context only. The macro supplies static-lifetime source identifiers.
void reportError(Source source, ErrorCode code, int32_t driver = 0,
                 uint32_t value = 0, uint32_t reference = 0);
Statistics statistics();
// Main loop only.
void processErrors();
void showStatus();
void showLast();
void clearErrors();
}  // namespace Diagnostics

#if DIAGNOSTICS_SOURCE
#ifdef __FILE_NAME__
#define DIAGNOSTICS_FILE __FILE_NAME__
#else
#define DIAGNOSTICS_FILE __FILE__
#endif
#define REPORT_ERROR(...) ::Diagnostics::reportError({DIAGNOSTICS_FILE, __func__, __LINE__}, __VA_ARGS__)
#else
#define REPORT_ERROR(...) ::Diagnostics::reportError({}, __VA_ARGS__)
#endif
