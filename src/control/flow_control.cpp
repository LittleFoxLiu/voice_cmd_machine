#include "control/flow_control.h"

#include <Arduino.h>

#include "control/commands.h"
#include "output/display_control.h"
#include "control/microphone_control.h"
#include "input/serial_input.h"
#include "output/led.h"
#include "output/log.h"
#include "output/monitor.h"
#include "voice/recording.h"
#include "voice/voice_model.h"
#include "commands/voice_test.h"
#include "bluetooth/ble_bridge.h"

namespace {
constexpr unsigned long LOOP_YIELD_MS = 0x01;
bool flowStarted = false;
}  // namespace

void initializeFlowControl() {
  if (flowStarted) return;
  initializeSerialInput();
  initializeLED();
  initializeDisplayControl();
  if (initializeDisplay()) executeCommand("full");
  // Finish blocking display/model setup before I2S starts filling its DMA queue.
  voice_model_init();
  if (!Bluetooth::initialize()) Serial.println("BLE: initialization failed; voice/OLED remain available.");
  initializeMicrophoneControl();
  flowStarted = true;
}

void updateFlowControl() {
  if (!flowStarted) return;

  // Audio has priority. Input and recognition only request display work here;
  // they never wait for a complete OLED frame to be transmitted.
  handleMicrophoneControl();
  if (!recording_binary_frame_active()) handleSerialInput();
  if (!recording_is_busy()) voice_model_poll();
  if (!recording_binary_frame_active()) updateCommands();

  // Only bounded mailbox work here. Scanning/GATT waits live in the BLE worker.
  Bluetooth::update(!recording_is_busy() && !voiceTestIsBusy());

  // Drain audio again before allowing at most one display-transfer step.
  handleMicrophoneControl();
  // Display diagnostics must not appear inside a partial binary recording frame.
  if (!recording_binary_frame_active()) updateDisplayControl();
  // Drain ordinary text even when no trace command has ever run.
  if (!recording_is_busy() && !recording_binary_frame_active()) updateLog();
  recording_poll();
  delay(LOOP_YIELD_MS);
}
