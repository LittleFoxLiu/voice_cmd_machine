# Project instructions for agents

These instructions apply to the entire firmware project. Follow the existing
architecture when adding features. Classify each responsibility as input,
command handling, hardware output, or voice processing before choosing its file.
Explicit user instructions take precedence over this document.

## File structure and responsibilities

- `src/main.cpp`: initialization and bounded polling only. Keep feature logic,
  command parsing, rendering, recording, and inference in their own modules.
- `src/input/`: input adapters and hardware capture. `serial_input.cpp` collects
  serial tokens/arguments. `audio_capture.cpp` owns the microphone I2S interface
  and supplies mono PCM. Put additional input adapters here.
- `src/microphone_control.cpp`: microphone coordination, audio fan-out, startup
  background calibration, loud/quiet tracking, and the quiet display timeout.
  Keep this file at the source root with this name; do not recreate
  `src/input/microphone_input.cpp` or a generic `input.cpp` manager.
- `src/commands.cpp`: the central command registry, dispatch, and active-command
  updates. Keep it at the source root. Specific command behavior belongs in
  individual files under `src/commands/`.
- `src/commands/`: one file per command behavior, including rendering, LED
  behavior, and recording start/stop/status adapters. Use existing naming such
  as `display_hello.cpp`, `led_on.cpp`, and `record_start.cpp`.
- `src/output/`: basic LED/display hardware initialization, device state,
  diagnostics, and reusable low-level output operations. Keep command-specific
  behavior in the command files.
- `src/voice/`: recording and voice-recognition processing. Keep `recording.cpp`
  directly here. `voice_features.cpp` extracts model features; `voice_model.cpp`
  manages TFLite Micro inference and recognition decisions.
- `src/voice/generated/`: exported model data and generated metadata. Change
  these through the model export/install workflow rather than hand-editing
  model bytes or labels.
- `include/`: public declarations, grouped to match module responsibilities.
  Use `include/microphone_control.h`, `include/commands.h`,
  `include/commands/`, `include/input/`, `include/output/`, and `include/voice/`.
  Recording's public API is `include/voice/recording.h`; its existing binary
  protocol helper remains `include/input/recording_protocol.h`.
- `test/` and `scripts/`: host tests, hardware mocks, and verification tooling.
  Keep test-only code out of the firmware runtime.

Do not flatten these directories, duplicate implementations, or introduce a
parallel command dispatcher when adding a feature. Follow nearby naming and
comment styles. Use named constants for hardware/protocol values and hexadecimal
notation consistent with the surrounding code.

## Function-call workflow

Preserve these responsibility boundaries:

```text
Serial bytes
  -> input/serial_input.cpp
  -> executeCommand(name, arguments) in commands.cpp
  -> individual command file in commands/
  -> output hardware API or voice/recording.cpp

Microphone hardware
  -> input/audio_capture.cpp (sole I2S owner)
  -> microphone_control.cpp
     -> voice/recording.cpp (explicit dataset collection)
     -> voice/voice_model.cpp -> voice/voice_features.cpp + TFLite Micro
        -> showVoiceCommand() in commands/display_voice.cpp
        -> executeCommand("voice") -> display command -> output/monitor.cpp
     -> quiet timeout -> executeCommand("dark") -> display-off command
```

- Serial and microphone modules initialize and poll independently from `main`.
  Neither input adapter should call the other to process input.
- Inputs submit actions through `executeCommand()`. In particular, serial start,
  stop, and status requests must reach `recording.cpp` through their individual
  registered command files. Read-only recorder queries for polling/packet
  protection are allowed in the input adapters.
- Each command file self-registers one namespace-scope `const CommandHandler`.
  Registration must not touch hardware. Do not add a second manual registry or
  require a per-command header just to register a handler.
- Validate command-specific arguments inside the command implementation.
  Argument callbacks run synchronously; copy any data retained afterward.
- Choose the correct `CommandTarget`: LED, Display, or Recording. Commands replace
  only the active command for their own target. Preserve other targets' updates.
- Keep polling, command updates, capture, and serial output bounded. Do not add
  blocking waits or long delays that interrupt audio capture or other commands.
- Capture audio once and feed the same PCM to recording and recognition. Do not
  open a second I2S reader in recording, inference, or a command file.

## Behavior and hardware contracts

- Recognized voice phrases only display readable text on the OLED. They must
  never invoke onboard LED commands, even for phrases such as "light on".
  Explicit manual serial LED commands remain independent.
- The old "Ahh!!" loudness command is permanently removed. Do not restore it as
  a fallback, test mode, or response to a missing recognition model. Loudness
  tracking only supports quiet timing; five continuous seconds of quiet request
  display off. Accepted voice activity resets that timer.
- Recognition runs locally on the ESP32. Sending microphone audio to a laptop is
  reserved for explicit dataset recording commands, not normal recognition.
- Preserve the current model feature format, quantization, label mapping, and
  audio contract unless the requested change includes coordinated changes to
  training/export. Do not claim the placeholder model is a trained recognizer.
- Hardware is an ESP32-C3, INMP441 (SD=GPIO5, SCK=GPIO6, WS=GPIO7, L/R=GND), and
  SH1106 128x64 OLED (SDA=GPIO3, SCL=GPIO4, address `0x3C`). Preserve the SH1106-only
  implementation and existing wiring configuration.
- Preserve binary recording framing, PCM format, partial-write handling, and
  protection against interleaved serial log text. Keep the existing pause/reset
  behavior that prevents stale recognition results across recording/errors.

## Completing a change

1. Read the affected modules and their callers before editing. Extend the
   existing path through input, dispatch, processing, and output.
2. When moving or renaming a module, update headers, includes, function calls,
   native build scripts, tests, and documentation together. Check for stale
   paths and duplicate implementations.
3. Do not automatically compile firmware after code edits. The user prefers
   finishing once the requested code changes are complete. Run `platformio run`
   only when the user requests compilation or build-error diagnosis. For requested
   validation, the four native recording/input/command groups run with
   `./scripts/test_recording.ps1 -Compiler <path-to-g++>` in PowerShell.
   Clearly report when compilation was skipped or stopped.
4. For feature extraction, model, or protocol changes, also check the relevant
   tests in the sibling `voice_recog` project; keep its training/export and
   collection contracts synchronized. See `README.md` for that workflow.
5. Report what changed and which checks passed. Distinguish compilation, native
   tests, upload, and actual board observation. Never claim an upload or hardware
   test that did not happen.
