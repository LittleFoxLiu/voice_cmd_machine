#include "input/serial_input.h"

#include <Arduino.h>
#include <ctype.h>

#include "control/commands.h"
#include "voice/recording.h"

namespace {
constexpr size_t MAX_BYTES_PER_POLL = 0x40;
char serialWord[0x20];
size_t wordLength = 0;
bool wordTooLong = false;

void finishWord() {
  if (wordTooLong) {
    Serial.println("Input word too long. Ignored.");
  } else if (wordLength > 0) {
    serialWord[wordLength] = '\0';
    executeCommand(serialWord);
  }
  wordLength = 0;
  wordTooLong = false;
}
}

void initializeSerialInput() {
  wordLength = 0;
  wordTooLong = false;
  Serial.begin(115200);
}

void handleSerialInput() {
  // Keep parser diagnostics out of an unfinished binary recording packet.
  if (recording_binary_frame_active()) return;
  size_t remaining = MAX_BYTES_PER_POLL;
  while (remaining > 0 && Serial.available() > 0) {
    --remaining;
    const int incomingByte = Serial.read();
    if (incomingByte < 0) break;
    const char incoming = static_cast<char>(incomingByte);
    if (isspace(static_cast<unsigned char>(incomingByte))) {
      finishWord();
    } else if (!wordTooLong) {
      if (wordLength < sizeof(serialWord) - 1) serialWord[wordLength++] = incoming;
      else wordTooLong = true;
    }
  }
}
