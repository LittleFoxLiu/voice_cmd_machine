#include <Arduino.h>

#include "commands.h"
#include "microphone_control.h"
#include "input/serial_input.h"
#include "voice/recording.h"
#include "voice/voice_model.h"
#include "output/led.h"
#include "output/monitor.h"

void setup() {
  // Start serial first so microphone initialization can print diagnostics.
  initializeSerialInput();
  initializeMicrophoneControl();
  initializeLED();

  if (initializeDisplay()) {
    executeCommand("full");
  }
  voice_model_init();
}

void loop() {
  if (!recording_binary_frame_active()) handleSerialInput();
  handleMicrophoneControl();
  if (!recording_is_busy()) voice_model_poll();
  if (!recording_binary_frame_active()) updateCommands();
  recording_poll();
  delay(1);
}
