#pragma once

// Owns application initialization order; microphone capture starts last.
void initializeFlowControl();
// Runs one scheduling pass, with audio service between other bounded work.
void updateFlowControl();
