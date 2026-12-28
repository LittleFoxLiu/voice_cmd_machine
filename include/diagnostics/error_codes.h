#pragma once
#include <stdint.h>

enum class ErrorSeverity : uint8_t { Info, Warning, Error, Critical };

// One source of truth for names, stable E numbers and message definitions.
enum class ErrorCode : uint8_t {
#define DIAGNOSTIC(name, number, severity, text, details) name,
#include "diagnostics/error_catalog.def"
#undef DIAGNOSTIC
  Count
};
