#pragma once
#include <stdint.h>

namespace DisplayConfig {
constexpr uint32_t I2C_FREQUENCY = 0x061A80;  // Selected SH1106 clock: 400 kHz.
}  // namespace DisplayConfig

// SH1106 mode bytes shared by display commands and scheduled frame transfers.
namespace DisplayMode {
constexpr uint8_t POWER_OFF = 0xAE;
constexpr uint8_t POWER_ON = 0xAF;
constexpr uint8_t NORMAL = 0xA6;
constexpr uint8_t USE_RAM = 0xA4;
constexpr uint8_t ALL_PIXELS_ON = 0xA5;
constexpr uint8_t SET_CONTRAST = 0x81;
constexpr uint8_t MAX_CONTRAST = 0xFF;
}  // namespace DisplayMode
