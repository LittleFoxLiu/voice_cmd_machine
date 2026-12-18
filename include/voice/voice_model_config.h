#pragma once
#include <stddef.h>
#include <stdint.h>

#ifndef VOICE_MODEL_ALLOW_SMOKE
#define VOICE_MODEL_ALLOW_SMOKE 0
#endif
#ifndef VOICE_MODEL_VERIFY_GOLDEN
#define VOICE_MODEL_VERIFY_GOLDEN 0
#endif
#ifndef VOICE_BENCHMARK
#define VOICE_BENCHMARK 0
#endif
#ifndef VOICE_INFERENCE_STEP_SAMPLES
#define VOICE_INFERENCE_STEP_SAMPLES 0x0640
#endif
// detail64 now matches float32 training. The old 624 ms cap was measured
// for the previous integer frontend/model; keep it disabled until recalibrated.
#ifndef VOICE_RESULT_MAX_AGE_MS
#define VOICE_RESULT_MAX_AGE_MS 0x00
#endif
namespace VoiceModelConfig {
constexpr size_t MAX_TENSOR_ARENA_BYTES = 0x25800;  // 150 KiB hard limit.
constexpr size_t INFERENCE_STEP_SAMPLES = VOICE_INFERENCE_STEP_SAMPLES; // Optimized window stride: 100 ms.
constexpr uint32_t WORKER_STACK_BYTES = 0x2000;   // 8 KiB.
constexpr float MIN_MARGIN = 0.15f;
constexpr uint8_t CONFIRMATIONS = 0x02;
constexpr unsigned long DUPLICATE_SUPPRESSION_MS = 0x03E8;
constexpr unsigned long RESULT_MAX_AGE_MS = VOICE_RESULT_MAX_AGE_MS; // Zero disables age rejection.
constexpr unsigned long LOG_INTERVAL_MS = 0x03E8;
}
