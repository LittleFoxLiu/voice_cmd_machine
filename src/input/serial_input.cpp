#include "input/serial_input.h"

#include <Arduino.h>
#include <ctype.h>

#include "commands.h"

namespace {
char serialWord[32];
size_t wordLength = 0;
bool wordTooLong = false;
}  // namespace

void initializeSerialInput() {
  wordLength = 0;
  wordTooLong = false;
  Serial.begin(115200);
}

void handleSerialInput() {
  while (Serial.available() > 0) {
    const int incomingByte = Serial.read();
    if (incomingByte < 0) {
      break;
    }

    // Spaces, tabs, and Enter finish a word. Partial words survive loop calls.
    if (isspace(static_cast<unsigned char>(incomingByte))) {
      if (wordTooLong) {
        Serial.println("Input word too long. Ignored.");
      } else if (wordLength > 0) {
        serialWord[wordLength] = '\0';
        executeCommand(serialWord);
      }
      wordLength = 0;
      wordTooLong = false;
    } else if (!wordTooLong) {
      if (wordLength < sizeof(serialWord) - 1) {
        serialWord[wordLength++] = static_cast<char>(incomingByte);
      } else {
        // Discard the whole word, including any trailing command-like bytes.
        wordTooLong = true;
      }
    }
  }
}
