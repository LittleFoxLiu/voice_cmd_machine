#pragma once

#include <stdint.h>

namespace MicrophoneInputConfig {
constexpr uint8_t SD_PIN = 0x05;
constexpr uint8_t SCK_PIN = 0x06;
constexpr uint8_t WS_PIN = 0x07;
constexpr uint32_t SAMPLE_RATE_HZ = 0x3E80;  // 16 kHz.

constexpr unsigned long STARTUP_IGNORE_MS = 0x01F4;  // 500 ms.
// Keep the surroundings quiet during these first 2 seconds of captured audio.
constexpr unsigned long BACKGROUND_CALIBRATION_MS = 0x07D0;
// Loud means a peak greater than this multiple of the initial background peak.
constexpr float LOUD_PEAK_MULTIPLIER = 10.0f;
constexpr unsigned long QUIET_DISPLAY_OFF_MS = 0x1388;  // 5 s continuously quiet.
constexpr bool LOG_LEVELS = false;  // Enable one peak report per second for tuning.
}  // namespace MicrophoneInputConfig

bool initializeMicrophoneInput();
void handleMicrophoneInput();
// Latest peak amplitude, scaled to 16-bit PCM and measured relative to its mean.
float getMicrophonePeak();
