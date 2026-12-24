#pragma once
#include <stdint.h>
namespace WakeConfig {
constexpr char LABEL[] = "command";
constexpr float MIN_CONFIDENCE = 0.90f;
constexpr float MIN_MARGIN = 0.15f;
constexpr uint32_t LISTEN_MS = 10000;
}
