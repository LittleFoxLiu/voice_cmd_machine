#pragma once

// Initialize serial communication and reset the word parser.
void initializeSerialInput();
// Read a bounded batch of bytes and dispatch each whitespace-delimited keyword.
// Partial words continue on the next scheduling pass; serial has no arguments.
void handleSerialInput();
