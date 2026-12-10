#pragma once

using InputWordHandler = void (*)(const char *word);

void initializeInput(InputWordHandler handler);
void handleInput();

// Shared entry point for complete words from serial or future input sources.
// The handler consumes the word immediately; it does not retain the pointer.
void submitInputWord(const char *word);
