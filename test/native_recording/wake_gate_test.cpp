#include <cassert>
#include <limits>
#include "voice/wake_gate.h"
#include "voice/wake_config.h"

int main() {
  VoiceRecognition::WakeGate gate;
  assert(!gate.listening(100));
  assert(!gate.observeWake(0.49f, 0.50f, 100));
  assert(!gate.observeWake(0.90f, 0.14f, 110));
  assert(!gate.observeWake(std::numeric_limits<float>::quiet_NaN(), 0.50f, 120));
  assert(!gate.observeWake(0.50f, 0.15f, 130));
  assert(gate.observeWake(0.50f, 0.15f, 150));
  assert(gate.listening(150));
  assert(!gate.observeWake(0.99f, 0.50f, 200));
  assert(gate.listening(150 + WakeConfig::LISTEN_MS - 1));
  gate.consume();
  assert(!gate.listening(151));
  assert(gate.observeWake(0.80f, 0.15f, 300));
  assert(!gate.listening(300 + WakeConfig::LISTEN_MS));

  // A weak score or unrelated label breaks the two-result prefix sequence.
  assert(!gate.observeWake(0.60f, 0.20f, 3000));
  assert(!gate.observeWake(0.49f, 0.20f, 3010));
  assert(!gate.observeWake(0.60f, 0.20f, 3020));
  gate.clearConfirmation();
  assert(!gate.observeWake(0.60f, 0.20f, 3030));
  assert(gate.observeWake(0.60f, 0.20f, 3040));

  gate.reset();
  assert(!gate.listening(3041));
  assert(gate.observeWake(0.80f, 0.20f, UINT32_MAX - 5));
  assert(gate.listening(4));
  gate.reset();
  assert(!gate.listening(5));
}
