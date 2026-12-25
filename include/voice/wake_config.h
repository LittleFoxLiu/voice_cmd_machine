#pragma once
#include <stdint.h>
namespace WakeConfig {
constexpr char LABEL[] = "command";
constexpr float MIN_CONFIDENCE = 0.90f;
constexpr float SINGLE_RESULT_CONFIDENCE = 0.95f;
constexpr float MIN_MARGIN = 0.15f;
constexpr uint8_t CONFIRMATIONS = 0x02;
static_assert(MIN_CONFIDENCE > 0 && MIN_CONFIDENCE <= SINGLE_RESULT_CONFIDENCE &&
              SINGLE_RESULT_CONFIDENCE <= 1, "Invalid wake-prefix thresholds.");
constexpr uint32_t LISTEN_MS = 2000;
}
