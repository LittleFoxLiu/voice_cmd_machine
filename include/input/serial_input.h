#pragma once

// Initialize serial communication and reset the word parser.
void initializeSerialInput();
// Read available serial bytes and send complete words to the command handler.
void handleSerialInput();

// Recording commands: record label [number] + Enter; stoprecord; recordstatus.
