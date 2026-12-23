#pragma once
#include <stdint.h>

// Calibrated decision policy. Keep model-specific evidence with changes.
namespace RecognitionConfig {
// Thresholds carried over from the December 20 replay. See docs/VOICE_ACCEPTANCE.md.
constexpr float MIN_CONFIDENCE = 0.37890625f;
constexpr float MIN_MARGIN = 0.15f;
constexpr uint8_t CONFIRMATIONS = 0x02;
// Strictly higher confidence can dispatch on the first qualifying result.
constexpr float SINGLE_RESULT_CONFIDENCE = 0.8046875f;
constexpr uint32_t COMMAND_BLOCK_MS = 0x01F4;  // 500 ms after an accepted dispatch.
static_assert(MIN_CONFIDENCE > 0 && MIN_CONFIDENCE <= SINGLE_RESULT_CONFIDENCE &&
              SINGLE_RESULT_CONFIDENCE <= 1, "Invalid calibrated voice thresholds.");
}
