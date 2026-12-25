#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "commands/wake_command.h"
#include "control/commands.h"
#include "output/log.h"
#include "voice/wake_config.h"

namespace {
std::vector<std::string> calls;
std::vector<std::string> messages;
VoicePrediction wakeWord{WakeConfig::LABEL, nullptr, 0.80f, 0.20f, 0, 0};
VoicePrediction moderateWake{WakeConfig::LABEL, nullptr, 0.65f, 0.20f, 0, 0};
VoicePrediction weakWake{WakeConfig::LABEL, nullptr, 0.49f, 0.20f, 0, 0};
VoicePrediction light{"light_on", "voice", 0.99f, 0.30f, 0, 0};
VoicePrediction moderateLight{"light_on", "voice", 0.85f, 0.30f, 0, 0};
VoicePrediction unknown{"unknown", nullptr, 0.99f, 0.30f, 0, 0};
}

void executeCommand(const char *command, const char *arguments) {
  calls.emplace_back(std::string(command) + ":" + (arguments ? arguments : ""));
}
bool queueSerialText(const char *text, SerialTextKind kind) {
  assert(kind == SerialTextKind::Message);
  messages.emplace_back(text);
  return true;
}

int main() {
  WakeCommand::reset();
  assert(!WakeCommand::process(light, 1, true, 100).logDecision);
  assert(!WakeCommand::process(weakWake, 0, true, 200).logDecision);
  assert(calls.empty());

  assert(!WakeCommand::process(moderateWake, 0, true, 250).logDecision);
  assert(calls.empty());
  assert(!WakeCommand::process(moderateWake, 0, true, 300).logDecision);
  assert(calls.size() == 1 && calls.back() == "voice:ready");
  assert(messages.size() == 1);
  assert(!WakeCommand::process(wakeWord, 0, true, 350).logDecision);
  assert(calls.size() == 1); // Overlapping wake results do not restart the window.
  const auto reject = WakeCommand::process(unknown, 12, true, 400);
  assert(reject.logDecision && !reject.decision.accepted);
  const auto first = WakeCommand::process(moderateLight, 1, true, 500);
  assert(first.logDecision && !first.decision.accepted);
  const auto second = WakeCommand::process(moderateLight, 1, true, 550);
  assert(second.logDecision && second.decision.accepted);
  assert(calls.size() == 2 && calls.back() == "recognized:light_on");
  assert(!WakeCommand::process(light, 1, true, 600).logDecision); // Consumed only on confirmation.

  WakeCommand::reset();
  WakeCommand::process(wakeWord, 0, true, 1000);
  WakeCommand::process(wakeWord, 0, true, 1500);
  assert(!WakeCommand::process(light, 1, true, 1000 + WakeConfig::LISTEN_MS).logDecision);
  WakeCommand::reset();
  WakeCommand::process(wakeWord, 0, true, 4000);
  WakeCommand::resetAcceptance(); // A stale inference does not close the opportunity.
  assert(WakeCommand::process(light, 1, true, 4001).decision.accepted);
  WakeCommand::reset();
  assert(!WakeCommand::process(light, 1, true, 4002).logDecision);
  // A non-prefix result and an inference reset each break prefix confirmation.
  const size_t beforePrefix = calls.size();
  WakeCommand::process(moderateWake, 0, true, 5000);
  WakeCommand::process(unknown, 12, true, 5010);
  WakeCommand::process(moderateWake, 0, true, 5020);
  assert(calls.size() == beforePrefix);
  WakeCommand::clearConfirmation();
  WakeCommand::process(moderateWake, 0, true, 5030);
  assert(calls.size() == beforePrefix);
  WakeCommand::process(moderateWake, 0, true, 5040);
  assert(calls.size() == beforePrefix + 1 && calls.back() == "voice:ready");
  std::puts("PASS: wake ready display, rejected-result retry, two-result confirmation, fixed timeout, and reset.");
}
