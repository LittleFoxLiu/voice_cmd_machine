#pragma once

// Initialize serial communication and reset the word parser.
void initializeSerialInput();
// Read a bounded batch of serial bytes and dispatch completed commands.
// Partial words/recording arguments continue on the next scheduling pass.
void handleSerialInput();

// Recording commands: record label [number] + Enter; stoprecord; recordstatus.
