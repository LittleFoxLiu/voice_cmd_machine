#pragma once

void executeCommand(const char *command);
// Call once per loop to advance active commands without blocking.
void updateCommands();
