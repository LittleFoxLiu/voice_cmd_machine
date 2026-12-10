#include "input/input.h"

#include <Arduino.h>
#include <ctype.h>

namespace {
InputWordHandler wordHandler = nullptr;
char word[32];
size_t wordLength = 0;
bool wordTooLong = false;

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
        word[wordLength] = '\0';
        submitInputWord(word);
      }
      wordLength = 0;
      wordTooLong = false;
    } else if (!wordTooLong) {
      if (wordLength < sizeof(word) - 1) {
        word[wordLength++] = static_cast<char>(incomingByte);
      } else {
        // Discard the whole word, including any trailing command-like bytes.
        wordTooLong = true;
      }
    }
  }
}
}  // namespace

void initializeInput(InputWordHandler handler) {
  wordHandler = handler;
  wordLength = 0;
  wordTooLong = false;
  Serial.begin(115200);
}

void submitInputWord(const char *inputWord) {
  if (wordHandler != nullptr && inputWord != nullptr && inputWord[0] != '\0') {
    wordHandler(inputWord);
  }
}

void handleInput() {
  handleSerialInput();

  // Future microphone integration goes here. Pass each recognized word to
  // submitInputWord() so all input sources share the same command handler.
}
