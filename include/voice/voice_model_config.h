#pragma once
#include <stddef.h>
#include <stdint.h>

#ifndef VOICE_INFERENCE_STEP_SAMPLES
#define VOICE_INFERENCE_STEP_SAMPLES 0x0140  // 320 samples = 20 ms at 16 kHz.
#endif
// The previous 624 ms limit was measured on a different model.
// Keep age rejection disabled pending fresh integer64 timing measurements.
#ifndef VOICE_RESULT_MAX_AGE_MS
#define VOICE_RESULT_MAX_AGE_MS 0x00
#endif
namespace VoiceModelConfig {
// detail64 uses about 19 KiB. Leave room for the BLE controller and I2S.
constexpr size_t RUNTIME_ARENA_BYTES = 0x6000;  // 24 KiB
constexpr size_t MAX_TENSOR_ARENA_BYTES = 0x25800;  // 150 KiB hard limit.
constexpr size_t INFERENCE_STEP_SAMPLES = VOICE_INFERENCE_STEP_SAMPLES; // Window stride: 20 ms.
constexpr uint32_t WORKER_STACK_BYTES = 0x2000;   // 8 KiB.
// Thresholds carried over from the December 20 replay. See docs/VOICE_ACCEPTANCE.md.
constexpr float MIN_CONFIDENCE = 0.37890625f;
constexpr float MIN_MARGIN = 0.15f;
constexpr uint8_t CONFIRMATIONS = 0x02;
// Strictly higher confidence can dispatch on the first qualifying result.
constexpr float SINGLE_RESULT_CONFIDENCE = 0.8046875f;
constexpr uint32_t COMMAND_BLOCK_MS = 0x01F4;  // 500 ms after an accepted dispatch.
static_assert(MIN_CONFIDENCE > 0 && MIN_CONFIDENCE <= SINGLE_RESULT_CONFIDENCE &&
              SINGLE_RESULT_CONFIDENCE <= 1, "Invalid calibrated voice thresholds.");
constexpr unsigned long RESULT_MAX_AGE_MS = VOICE_RESULT_MAX_AGE_MS; // Zero disables age rejection.
constexpr unsigned long LOG_INTERVAL_MS = 0x03E8;
}
