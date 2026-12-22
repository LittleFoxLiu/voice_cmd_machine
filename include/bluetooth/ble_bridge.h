#pragma once
namespace Bluetooth {
bool initialize();
void update(bool allowVoiceDelivery = true);
bool queueLightCommand(const char *label);
void reportStatus();
} // namespace Bluetooth
