#pragma once

// Main-loop text sink. PlatformIO's log2file monitor filter saves serial text on the computer.
// Messages are copied immediately into a fixed queue; no audio or heap allocation.
bool startLog();
bool writeLog(const char *information);
void stopLog();
void updateLog();
void reportLogStatus();
