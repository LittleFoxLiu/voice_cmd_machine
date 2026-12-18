# Project instructions for agents

These instructions apply to the entire firmware project. Explicit user
instructions take precedence. The user wants the workflow kept as clean as
possible, with scheduling, input, output, command behavior, and voice processing
in their own classified directories and files.

## Code changes require an explicit request

- Do not change code unless the user explicitly asks you to change or implement it.
- Questions, explanations, feasibility discussions, proposed approaches, and read-only inspection do not authorize implementation.
- A question such as "Can the 1.5-second age limit be removed?" is not permission to remove it.
- A request to continue or "proceed" during a discussion does not authorize code changes without an explicit implementation request.
- This includes firmware source, generated code, scripts, configuration, and tests. Previously paused changes remain paused until explicitly requested.
- Explicitly requested documentation and saved-instruction updates are allowed; keep them separate from code changes.

## Current detail64 model contract

- The checkout remains `feature/voice-integer-fft`, but the adopted detail64 model
  requires the current default `VOICE_FIXED_FFT=0` float32 radix-2 frontend.
  Do not restore integer FFT without numerical parity checks against its trainer.
- Use 64 Mel bands and `[1,49,64,1]` int8 input; buffer/cache sizes and shape checks
  derive from `MEL_BINS`/`FEATURE_COUNT`. Keep the other audio/frontend settings.
- Installed model/metadata come from the adopted_detail64_20261218 export. Do not
  mix these bytes with old metadata or regenerate them from another recipe.
- The old 624 ms integer-model cap is disabled pending new measurements; do not
  claim allocation, performance, overflow, or live recognition has been verified.
- The user narrowed this update to firmware changes/install only: no smoke test,
  build, or upload was performed. Future validation still requires authorization.

## Architecture and file placement

- `src/main.cpp` contains only Arduino `setup()`/`loop()` delegation to the flow
  controller. Do not add feature logic, initialization sequences, or polling
  decisions there.
- `src/control/flow_control.cpp` owns application initialization order and runtime
  scheduling. Add new module initialization/update calls here. Initialize slow
  display/model resources before starting microphone capture. Preserve audio
  priority, bounded display steps, and binary-recording packet protection.
- `src/control/commands.cpp` owns automatic command registration, dispatch, and
  independent active-command targets. Its registration API is declared in
  `include/control/command_handler.h`.
- `src/control/microphone_control.cpp` coordinates audio fan-out, startup
  background calibration, loud/quiet tracking, and the quiet display timeout.
  It must not own display-transfer scheduling or implement recognition features.
- `src/output/display_control.cpp` lives beside `src/output/monitor.cpp` and
  owns resumable display-update state, request replacement, and deferred retries.
  Its header is `include/output/display_control.h`. Drawing stays in command
  files; the flow controller schedules display steps and the monitor driver
  performs low-level transfers. Keep this display-specific module in `output/`.
- `src/input/` contains input adapters and capture drivers. `serial_input.cpp`
  parses a bounded number of bytes per pass; `audio_capture.cpp` is the sole I2S
  owner and returns microphone PCM. Hardware pin configuration belongs in
  `include/input/audio_capture.h`, not in a controller. Neither input adapter
  calls the other.
- `src/commands/` contains individual command implementations, including display
  rendering, LED behavior, and recording start/stop/status adapters. New commands
  follow nearby naming and self-registration patterns.
- `src/output/` contains basic hardware initialization, device state, diagnostics,
  bounded low-level output operations, and per-device update controllers such
  as `display_control.cpp`. Keep whole-program scheduling in `control/` and
  command-specific drawing/behavior in `commands/`.
- `src/voice/` contains recording and recognition processing. Keep `recording.cpp`
  directly here. `voice_features.cpp` implements the model feature contract;
  `voice_model.cpp` manages TFLite Micro inference and prediction acceptance.
- `src/voice/generated/` contains exported model data and metadata. Use the model
  export/install workflow instead of hand-editing byte arrays or generated labels.
- `include/` mirrors these responsibilities: `control/`, `input/`, `output/`,
  `commands/`, and `voice/`. Recording's public API is `voice/recording.h`; the
  existing protocol helper remains `input/recording_protocol.h`.
- `test/` and `scripts/` contain host mocks, regression tests, and verification
  tools. Keep test-only code out of the firmware runtime.

Do not recreate the old root-level `commands.cpp` or `microphone_control.cpp`,
or add a generic input manager that merges independent adapters.

## Keep future changes clean

- Before future code modifications, briefly propose which modules should own
  the changed responsibilities and describe the call flow. For a small local
  change, identifying the existing owner is sufficient.
- Creating new files or controller modules is allowed when it improves the
  separation of responsibilities. Do not cram new handling into an unrelated
  file just to avoid adding a module.
- Put orchestration in `control/`, and let the flow controller schedule it.
  Keep hardware details in the corresponding driver and processing details in
  their own module. Avoid cross-calling input polling from an output transfer.
- Reuse existing controllers and public APIs. Avoid duplicate dispatchers,
  parallel scheduling loops, hidden hardware work in command constructors, or
  multiple owners of the same peripheral.
- For a future change crossing these boundaries, make a clean structural
  proposal as part of the work. Routine implementation within the user's
  authorized scope does not require a separate approval request.
- Follow nearby naming/comment styles. Use named hardware/protocol constants
  and hexadecimal notation consistent with the surrounding code.

## Call flow and scheduling contracts

```text
main.setup -> control/flow_control.initializeFlowControl
  -> serial / LED / display-controller / OLED / model initialization
  -> microphone capture initialization last

main.loop -> control/flow_control.updateFlowControl
  -> microphone service
  -> bounded serial parsing (when no partial binary packet)
  -> recognition results (when not recording)
  -> active command updates (when no partial binary packet)
  -> microphone service again
  -> one display-controller step (when no partial binary packet)
  -> recorder progress
  -> short task yield

serial line -> executeCommand(keyword, arguments) -> registered command -> output/voice backend
I2S capture -> microphone controller -> recording + recognition + quiet tracking
accepted recognition -> executeCommand("voice", label) -> registered voice command -> queued display frame
quiet timeout -> dark command -> queued display-off mode
```

- Serial input collects one CR/LF-terminated line and calls
  `executeCommand(keyword, arguments)`: first word selects the command, remaining
  text is its argument string, or `nullptr` when absent. Keep parsing generic;
  command-specific argument validation belongs in the registered command file.
  Do not add command-name comparisons, recording-specific parser state, registry
  metadata lookups, or a separate serial dispatcher. Send independent commands on
  separate lines. Preserve bounded reads, whole-line overflow rejection, and
  read-only recorder queries for partial-packet transport protection.
- Each command file self-registers a namespace-scope `const CommandHandler`.
  Constructors must not touch hardware. Do not require an extra command header
  or manual central list solely for registration.
- Command-specific argument validation belongs in the command file. Arguments
  are consumed synchronously; copy anything retained after the callback returns.
- LED, Display, Recording, and VoiceTest command targets are independent. A command must
  not replace an active command for a different target.
- Commands draw into the shared graphics buffer and queue a frame or short mode
  sequence. Queue acceptance is not confirmation that a frame reached hardware.
- A display step sends one short mode sequence or at most 16 framebuffer bytes.
  The output driver re-addresses each chunk. Retry failed steps on later passes;
  never loop through an entire frame or multiple retry attempts in one pass.
- A new display request replaces pending work. In particular, `dark` and `full`
  cancel unfinished frames so an old completion cannot override the newer mode.
  Drawing and display requests run on the main loop, never the inference worker.
- Preserve the single framebuffer unless a requested feature justifies another
  buffer. Do not grow an unbounded queue of frames or voice inference jobs.
- Capture audio once and feed the same PCM to recording and recognition. Do not
  open a second I2S reader or process audio opportunistically inside an OLED driver.
- Preserve partial-recording-packet guards: display diagnostics and other
  application serial text must not be interleaved with an unfinished binary frame.

## Behavior and hardware contracts

- Recognized voice phrases only display readable text on the OLED, even for
  phrases such as "light on". They never invoke onboard LED commands. Explicit
  manual serial LED commands remain independent.
- Recognition dispatches accepted labels through `executeCommand(command, label)`.
  Do not include command-specific headers or call command implementation helpers
  from recognition code. The registered voice callback owns label formatting,
  quiet-timer activity notification, and queuing the display frame.
- Keep the `test` command's registration, wait/capture/LED state, timeouts,
  and result dispatch together in `commands/voice_test.cpp`, as requested. Reuse
  its `CommandHandler` update callback through the normal `updateCommands()` loop;
  do not recreate a separate test controller CPP or a test-specific flow tick.
  Its independent `VoiceTest` target prevents recording/status commands from
  replacing the update callback. `include/commands/voice_test.h` only declares
  shared-PCM, busy-state, and capture-error hooks for other modules.
  Wait 1 s, capture exactly 16000 shared samples with the LED on, then display the
  raw best label via `executeCommand("voice", label)`. This explicit diagnostic
  may show low-confidence and reject labels; normal live filters remain in force.
  Reuse existing model buffers/worker, pause live/quiet handling during the test,
  prevent competing serial recordings, and clean up on errors/timeouts.
- The old "Ahh!!" loudness command is permanently removed. Do not restore it as
  a fallback or diagnostic command. Loudness only supports quiet timing; five
  continuous seconds of quiet request display off. Accepted voice activity
  restarts that timer.
- Recognition runs locally on the ESP32. Audio transmission to the laptop is
  reserved for explicit dataset recording, not normal recognition.
- Preserve feature extraction, quantization, labels, and audio format unless
  the request includes coordinated training/export changes. The placeholder
  model is not a trained speech recognizer.
- Hardware is ESP32-C3, INMP441 (SD=GPIO5, SCK=GPIO6, WS=GPIO7, L/R=GND), and
  SH1106 128x64 OLED (SDA=GPIO3, SCL=GPIO4, address `0x3C`). Keep the SH1106-only
  driver and global 180-degree rotation. Preserve existing wiring configuration.
- Preserve recording framing, CRC checks, partial writes, failure cleanup, and
  invalidation of old voice predictions across recording or audio errors.
- Recording start/error notifies `microphonePauseRecognitionForRecording()`;
  the controller calls `voice_model_pause_for_recording()` immediately, even if
  no PCM arrives. Never use `voice_model_process_audio(nullptr, 0)` as a lifecycle
  signal. The pause invalidates old predictions once and existing recording-busy
  guards preserve the pause until fresh audio can resume recognition.
- Dataset recording indicates only its capture interval through the existing
  command dispatcher: `executeCommand("on")`, then `executeCommand("off")`.
  Stop the indicator on complete capture, cancellation, capture failure, and
  timeout. `on` holds the LED steadily lit and `off` turns it off. Do not restore
  periodic blinking unless explicitly requested; voice predictions never drive LEDs.
- The `speak now` cue belongs only to the laptop recording UI. Do not emit it
  from firmware; firmware controls the capture LED and framed audio transfer.

## Completing changes and validation

1. Read affected modules and callers. Extend the existing input/dispatch/control/
   processing/output path, keeping lifecycle decisions in the flow controller.
2. When moving or renaming a module, update headers, includes, function calls,
   test scripts, tests, and documentation together. Check for stale references.
3. Do not automatically compile firmware after edits. The user prefers finishing
   once the requested code is complete. Run `platformio run` only when requested
   or when the task explicitly asks to diagnose build errors. Do not bypass this
   preference by automatically compiling host tests instead.
4. Update meaningful regression sources for behavioral changes. When validation
   is requested, `scripts/test_recording.ps1 -Compiler <path-to-g++>` compiles and
   runs seven native groups, including display transport, flow scheduling, and the voice test command.
5. For model/features or protocol changes, keep the sibling `voice_recog` project
   synchronized and use the relevant tests there when validation is requested.
6. Report actual checks, and distinguish source review, compilation, test runs,
   upload, and hardware observation. Never claim a check that was not performed.
