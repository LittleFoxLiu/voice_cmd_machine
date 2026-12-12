#pragma once

#include <stdint.h>

namespace MicrophoneInputConfig {
constexpr uint8_t SD_PIN = 0x05;
constexpr uint8_t SCK_PIN = 0x06;
constexpr uint8_t WS_PIN = 0x07;
constexpr uint32_t SAMPLE_RATE_HZ = 0x3E80;  // 16 kHz.

// RMS amplitude after scaling to signed 16-bit PCM; these are not dB SPL.
// Lower the loud threshold for greater sensitivity, or raise it to reject noise.
constexpr uint16_t LOUD_THRESHOLD_RMS = 0x0258;   // 600 PCM counts (twice the original threshold).
constexpr uint16_t QUIET_THRESHOLD_RMS = 0x0096;  // 150 PCM counts.
constexpr unsigned long STARTUP_IGNORE_MS = 0x01F4;  // 500 ms.
constexpr unsigned long QUIET_REARM_MS = 0x00C8;     // 200 ms continuously quiet.
constexpr unsigned long TRIGGER_COOLDOWN_MS = 0x03E8; // At least 1 s between events.
constexpr unsigned long QUIET_DISPLAY_OFF_MS = 0x1388; // 5 s continuously quiet.
constexpr bool LOG_LEVELS = false;  // Enable one RMS report per second for tuning.
}  // namespace MicrophoneInputConfig

bool initializeMicrophoneInput();
void handleMicrophoneInput();
float getMicrophoneRms();
