#include "input/serial_input.h"

#include <Arduino.h>
#include <ctype.h>
#include <string.h>

#include "control/commands.h"
#include "voice/recording.h"

namespace {
constexpr size_t MAX_BYTES_PER_POLL = 0x40;
char serialWord[32];
size_t wordLength = 0;
bool wordTooLong = false;
bool recordingArguments = false;
char recordLine[0x60];
size_t recordLineLength = 0;
bool recordLineTooLong = false;

void finishRecordLine() {
  recordLine[recordLineLength] = '\0';
  if (recordLineTooLong) {
    Serial.println("Recording command too long. Ignored.");
  } else {
    executeCommand("record", recordLine);
  }
  recordingArguments = false;
  recordLineLength = 0;
  recordLineTooLong = false;
}

void finishWord() {
  if (wordTooLong) {
    Serial.println("Input word too long. Ignored.");
  } else if (wordLength > 0) {
    serialWord[wordLength] = '\0';
    if (strcmp(serialWord, "record") == 0) {
      recordingArguments = true;
      recordLineLength = 0;
      recordLineTooLong = false;
    } else if (strcmp(serialWord, "stoprecord") == 0 ||
               strcmp(serialWord, "recordstatus") == 0) {
      executeCommand(serialWord);
    } else if (!recording_is_busy()) {
      executeCommand(serialWord);
    } else {
      Serial.println("Recording: command ignored while collecting; use stoprecord to cancel.");
    }
  }
  wordLength = 0;
  wordTooLong = false;
}
}

void initializeSerialInput() {
  wordLength = 0;
  wordTooLong = false;
  recordingArguments = false;
  recordLineLength = 0;
  recordLineTooLong = false;
  Serial.begin(115200);
}

void handleSerialInput() {
  // The recorder can split a binary frame across loops. Never interleave debug
  // text or command output with those bytes; stoprecord runs at the next boundary.
  if (recording_binary_frame_active()) return;
  // Leave time for audio and display steps even when serial input is continuous.
  size_t remaining = MAX_BYTES_PER_POLL;
  while (remaining > 0 && Serial.available() > 0) {
    --remaining;
    const int incomingByte = Serial.read();
    if (incomingByte < 0) break;
    const char incoming = static_cast<char>(incomingByte);
    if (recordingArguments) {
      if (incoming == '\r' || incoming == '\n') {
        finishRecordLine();
      } else if (!recordLineTooLong) {
        if (recordLineLength < sizeof(recordLine) - 1) recordLine[recordLineLength++] = incoming;
        else recordLineTooLong = true;
      }
      continue;
    }
    // Ordinary commands preserve the original whitespace-delimited behavior.
    if (isspace(static_cast<unsigned char>(incomingByte))) {
      finishWord();
      if (recordingArguments && (incoming == '\r' || incoming == '\n')) finishRecordLine();
    } else if (!wordTooLong) {
      if (wordLength < sizeof(serialWord) - 1) serialWord[wordLength++] = incoming;
      else wordTooLong = true;
    }
  }
}
