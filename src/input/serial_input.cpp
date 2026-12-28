#include "input/serial_input.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <ctype.h>

#include "control/commands.h"
#include "voice/recording.h"

namespace {
constexpr size_t MAX_BYTES_PER_POLL = 0x40;
char serialLine[0x80];
size_t lineLength = 0;
bool lineTooLong = false;

void finishLine() {
  if (lineTooLong) {
    REPORT_ERROR(ErrorCode::SerialLine);
  } else {
    serialLine[lineLength] = '\0';
    char *command = serialLine;
    while (isspace(static_cast<unsigned char>(*command))) ++command;

    // The first word selects the handler; its callback parses the remaining text.
    char *arguments = command;
    while (*arguments != '\0' && !isspace(static_cast<unsigned char>(*arguments))) ++arguments;
    if (*arguments != '\0') *arguments++ = '\0';
    while (isspace(static_cast<unsigned char>(*arguments))) ++arguments;

    char *end = serialLine + lineLength;
    while (end > arguments && isspace(static_cast<unsigned char>(end[-1]))) --end;
    *end = '\0';
    if (*command != '\0') executeCommand(command, *arguments != '\0' ? arguments : nullptr);
  }
  lineLength = 0;
  lineTooLong = false;
}
}

void initializeSerialInput() {
  lineLength = 0;
  lineTooLong = false;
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
    if (incoming == '\r' || incoming == '\n') {
      finishLine();
    } else if (!lineTooLong) {
      if (lineLength < sizeof(serialLine) - 1) serialLine[lineLength++] = incoming;
      else lineTooLong = true;
    }
  }
}
