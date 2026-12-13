#pragma once

// Arguments are consumed synchronously; commands must copy any data they retain.
void executeCommand(const char *command, const char *arguments = nullptr);
// Call once per loop to advance active commands without blocking.
void updateCommands();
