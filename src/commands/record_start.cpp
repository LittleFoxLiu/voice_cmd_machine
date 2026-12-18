#include "control/command_handler.h"

#include <Arduino.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "voice/recording.h"
#include "commands/voice_test.h"

namespace {
constexpr size_t MAX_ARGUMENT_BYTES = 0x60;
void usage() {
  Serial.println("Usage: executeCommand(\"record\", \"label [positive_sample_number]\").");
}

void run(const char *arguments) {
  if (voiceTestIsBusy()) {
    Serial.println("Recording: voice test is busy; retry afterward.");
    return;
  }
  if (arguments == nullptr || arguments[0] == '\0' ||
      strlen(arguments) >= MAX_ARGUMENT_BYTES) {
    usage();
    return;
  }
  // Parse a local copy; callers may reuse argument storage after this callback
  // returns. recording_start copies the label it retains.
  char buffer[MAX_ARGUMENT_BYTES];
  strcpy(buffer, arguments);
  char *save = nullptr;
  char *label = strtok_r(buffer, " \t", &save);
  char *number = strtok_r(nullptr, " \t", &save);
  char *extra = strtok_r(nullptr, " \t", &save);
  uint32_t sampleNumber = 0;
  bool valid = label != nullptr && extra == nullptr;
  if (number != nullptr) {
    for (const char *digit = number; *digit != '\0'; ++digit) {
      if (*digit < '0' || *digit > '9') valid = false;
    }
    errno = 0;
    char *end = nullptr;
    const unsigned long parsed = strtoul(number, &end, 10);
    if (errno != 0 || end == number || *end != '\0' || parsed == 0 || parsed > UINT32_MAX) valid = false;
    sampleNumber = static_cast<uint32_t>(parsed);
  }
  if (valid) recording_start(label, sampleNumber);
  else usage();
}
const CommandHandler handler{"record", CommandTarget::Recording, run};
}  // namespace
