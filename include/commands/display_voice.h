#pragma once

// Display a recognized label as readable text (underscores become spaces).
// Voice recognition uses this output only; it never calls the LED commands.
void showVoiceCommand(const char *label);
