#pragma once
#include <stdint.h>

#ifndef DIAGNOSTICS_SOURCE
#define DIAGNOSTICS_SOURCE 1
#endif

namespace Diagnostics {
namespace Config {
constexpr uint8_t QUEUE_SIZE = 8;
constexpr uint32_t REPEAT_MS = 2000;
constexpr uint32_t POLL_MS = 100;
// Advisory starting points only. None of these values controls a device or result.
constexpr uint32_t SAMPLE_GAP_MS = 500;
constexpr uint32_t JOB_WAIT_MS = 500;
constexpr uint32_t PROCESSING_MS = 750;
constexpr uint32_t PREDICTION_MS = 1000;
constexpr uint32_t DISPLAY_MS = 1500;
constexpr uint32_t LOOP_MS = 150;
constexpr uint32_t HEAP_MIN_BYTES = 8192;
constexpr uint32_t HEAP_POLL_MS = 1000;
}  // namespace Config
}  // namespace Diagnostics
