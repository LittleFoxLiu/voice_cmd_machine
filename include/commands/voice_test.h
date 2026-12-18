#pragma once
#include <stddef.h>
#include <stdint.h>

// Shared-audio hooks for the test command; execution/update stay private to its CPP.
bool voiceTestIsBusy();
void processVoiceTestAudio(const int16_t *samples, size_t count);
void voiceTestCaptureError();
