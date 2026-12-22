#include "voice/voice_acceptance.h"
#include "voice/voice_model_config.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>

using VoiceRecognition::AcceptanceFilter;
namespace Config = VoiceModelConfig;
int main() {
  AcceptanceFilter filter;
  const float high = Config::SINGLE_RESULT_CONFIDENCE;
  const float low = Config::MIN_CONFIDENCE;
  const uint32_t block = Config::COMMAND_BLOCK_MS;
  auto process = [&](int label, float confidence, uint32_t at, bool mapped = true,
                     float margin = Config::MIN_MARGIN, bool production = true) {
    return filter.process(label, confidence, margin, mapped, production, at);
  };
  // First boot has no artificial blocking interval. Exactly A still needs two.
  auto d = process(0, high, 0);
  assert(!d.accepted && d.confirmations == 1);
  d = process(0, high, 1);
  assert(d.accepted && !d.duplicate && d.confirmations == 2);
  filter.reset();
  d = process(0, high + 0.01f, 0);
  assert(d.accepted && !d.duplicate && d.confirmations == 1);
  // Every command is blocked before expiry, including high-confidence labels.
  d = process(1, 0.99f, block - 1);
  assert(!d.accepted && d.confirmations == 0 && d.blockRemainingMs == 1);
  assert(std::strcmp(d.reason, "cooldown") == 0);
  // Exactly B qualifies; two fresh results are needed after blocking ends.
  d = process(1, low, block);
  assert(!d.accepted && d.confirmations == 1 && d.blockRemainingMs == 0);
  d = process(1, low, block + 1);
  assert(d.accepted && d.confirmations == 2);
  // Weak scores reset confirmation, but cannot rearm an already accepted label.
  process(1, low - 0.01f, 2 * block + 1);
  d = process(1, 0.99f, 3 * block);
  assert(!d.accepted && d.duplicate && std::strcmp(d.reason,"duplicate") == 0);
  process(11, 0.99f, 3 * block + 1, false);
  d = process(1, 0.99f, 3 * block + 2);
  assert(d.accepted);
  // Margin, mapping and production gates still apply to one-shot scores.
  filter.reset();
  d = process(2, 0.99f, 0, true, Config::MIN_MARGIN - 0.01f);
  assert(!d.accepted && d.confirmations == 0);
  d = process(11, 0.99f, 1, false);
  assert(!d.accepted);
  d = process(2, 0.99f, 2, true, Config::MIN_MARGIN, false);
  assert(!d.accepted && std::strcmp(d.reason,"nonproduction") == 0);
  filter.reset();
  d = process(2, low - 0.01f, 0);
  assert(!d.accepted && d.confirmations == 0);
  d = process(2, std::numeric_limits<float>::quiet_NaN(), 1);
  assert(!d.accepted);
  // Failure clears pending evidence. Label changes also restart confirmation.
  process(2, low, 2);
  filter.clearConfirmation();
  d = process(2, low, 3);
  assert(!d.accepted && d.confirmations == 1);
  d = process(3, low, 4);
  assert(!d.accepted && d.confirmations == 1);
  d = process(3, low, 5);
  assert(d.accepted);
  // Clearing pending evidence cannot cancel a running command block.
  filter.clearConfirmation();
  d = process(4, 0.99f, 6);
  assert(!d.accepted && d.blockRemainingMs == block - 1);
  // Normal uint32_t millis wraparound preserves the full blocking duration.
  filter.reset();
  const uint32_t start = 0xFFFFFF80;
  assert(process(0, 0.99f, start).accepted);
  assert(!process(1, 0.99f, start + block - 1).accepted);
  assert(process(1, 0.99f, start + block).accepted);
  // Full capture/lifecycle resets start a fresh recognition epoch.
  filter.reset();
  assert(process(1, 0.99f, 0).accepted);
}
