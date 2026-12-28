#pragma once

namespace Diagnostics {
// Main loop only. Start after blocking setup, then tick after the display step.
void initializeMonitor();
void updateMonitor();
void showSystemStatus();
}  // namespace Diagnostics
