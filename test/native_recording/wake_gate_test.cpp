#include <cassert>
#include "voice/wake_gate.h"
#include "voice/wake_config.h"
int main() {
 VoiceRecognition::WakeGate gate;
 assert(!gate.listening(100));
 assert(!gate.observeWake(0.89f, 0.5f, 100));
 assert(!gate.observeWake(0.99f, 0.14f, 100));
 assert(gate.observeWake(0.91f, 0.16f, 100));
 assert(gate.listening(100));
 assert(gate.listening(100 + WakeConfig::LISTEN_MS - 1));
 gate.consume(); assert(!gate.listening(101));
 assert(gate.observeWake(0.99f, 0.5f, 200));
 assert(!gate.listening(200 + WakeConfig::LISTEN_MS));
 assert(gate.observeWake(0.99f, 0.5f, UINT32_MAX - 5));
 assert(gate.listening(4));
 gate.reset(); assert(!gate.listening(5));
}
