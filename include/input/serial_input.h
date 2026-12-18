#pragma once

// Initialize serial communication and reset the line parser.
void initializeSerialInput();
// Read a bounded batch of bytes; dispatch one command and its arguments per line.
// Partial lines continue on the next scheduling pass. CR or LF ends a request.
void handleSerialInput();
