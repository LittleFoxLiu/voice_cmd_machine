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

- The active Chinese OLED experiment branches from integrated `main`. Firmware contains only
  the integer FFT backend with the current 64-band detail64 model; do not restore
  the alternate float FFT backend or the removed compile-time selector.
- `main` integrates the selected current code and `backup/integer-fft-20261220`
  is its fresh baseline snapshot. Old local float/backup branches were archived
  and removed on 2026-12-20; see `docs/BRANCHES.md` for recovery bundles.
- The trainer remains float32 radix-2; integer FFT is an approximation. The
  2026-12-18 reference comparison covered 115 synthetic signals, 140 held-out
  clips, and 1,111 rolling windows: input differences were at most one int8 level,
  with no changed labels or mapped-command eligibility decisions. Artifacts are in
  `../voice_recog/artifacts/diagnostics/integer64_20261218_210355/`.
  Two `unknown` windows crossed the raw confidence threshold; neither mapped to
  a command. That Python translation was checked against the existing 20-band C++ binary;
  those first checks did not compile or upload 64-band firmware. Subsequent OLED
  testing compiled the actual 64-band frontend (115 vectors plus four wrapped
  cases), verified cache reuse, and ran integer64 on the board. Evidence is under
  `../voice_recog/artifacts/diagnostics/oled_speed_20261218_213347/`. Keep Python,
  native C++, board timing and spoken accuracy claims separate.
- Recognition window stride is currently 320 samples (20 ms) at 16 kHz; each
  window still covers one second. Preserve frame-hop alignment and the bounded
  single-worker/latest-window scheduler; this setting is not a measured rate.
- Use 64 Mel bands and `[1,49,64,1]` int8 input; buffer/cache sizes and shape checks
  derive from `MEL_BINS`/`FEATURE_COUNT`. Keep the other audio/frontend settings.
- Identify the workspace model by `src/voice/generated/model_metadata.json`
  and the generated C++ bytes. The selected export is `adopted_detail64_20261218`
  (SHA256 prefix `89bda212bda0`). The December 20 calibration used a separate
  checkpoint (`54694083e18f`). See `docs/VOICE_ACCEPTANCE.md` for the comparison.
  Verify VLOG_MODEL separately on the board. Keep bytes and metadata together.
- Keep the old 624 ms result-age cap disabled. The integer64 OLED comparison
  measured roughly 249 ms median window age at two text updates per second with
  400 kHz partial uploads. This is not speech-to-display latency or an age bound.
- Runtime/allocation evidence now exists for integer64; consult the dated OLED
  reports for the last verified firmware image. Earlier 2.05 s feature readings
  belong to the float build. Do not claim live recognition accuracy was verified.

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
- `src/control/microphone_control.cpp` coordinates audio routing, startup
  background calibration, loud/quiet tracking, and the quiet display timeout.
  It must not own display-transfer scheduling or implement recognition features.
- `src/output/display_control.cpp` lives beside `src/output/monitor.cpp` and
  owns resumable display-update state, request replacement, and deferred retries.
  Its header is `include/output/display_control.h`. Still drawing stays in command
  files and moving graphics live in `src/animations/`; the flow controller schedules display steps and the monitor driver
  performs low-level transfers. Keep this display-specific module in `output/`.
- `src/input/` contains input adapters and capture drivers. `serial_input.cpp`
  parses a bounded number of bytes per pass; `audio_capture.cpp` is the sole I2S
  owner and returns microphone PCM. Hardware pin configuration belongs in
  `include/input/audio_capture.h`, not in a controller. Neither input adapter
  calls the other.
- `src/commands/` contains self-registering command adapters grouped by responsibility:
  `bluetooth/`, `display/`, `led/`, `recording/`, and `voice/`. Put new command
  implementations in the matching subfolder and keep hardware and processing
  details in their existing modules.
- Put each animation's artwork, timing and movement in `src/animations/` with
  its public interface in `include/animations/`. Register a Display command in
  `src/commands/` with an update callback. Start it via `executeCommand`.
  Wait for the single framebuffer to be free before drawing. Avoid delays,
  repeated serial messages and direct I2C access from animation code.
- `src/output/` contains basic hardware initialization, device state, diagnostics,
  bounded low-level output operations, and per-device update controllers such
  as `display_control.cpp`. Keep whole-program scheduling in `control/` and
  command-specific drawing/behavior in `commands/`.
- `src/voice/` contains recording and recognition processing. Keep `recording.cpp`
  directly here. `voice_features.cpp` implements the model feature contract;
  `voice_model.cpp` manages TFLite Micro inference and result logging.
  `src/commands/voice/wake_command.cpp` owns the timed wake opportunity,
  portable `voice_acceptance.cpp` decision state, and accepted-command dispatch.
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

## Agent self-testing and experiment branches

- Keep agent-created self-tests separate from the main application. Prefer
  isolated host tests, mocks, diagnostic scripts and saved artifacts instead of
  putting test logic in firmware modules or the normal runtime call flow.
- Before adding temporary self-test code or running an experiment that requires
  application/firmware instrumentation, create a dedicated `test/...` or
  `experiment/...` Git branch from the current development version. Commit the
  test setup and a concise procedure/results record there so the work can be
  reproduced. Store large/raw artifacts under the established diagnostics path.
- If on-device test code is necessary, keep its commands, build environments,
  fixtures, benchmark counters and test-only configuration on that test branch.
  Do not retain or merge temporary self-test code into `main`. Integrate only
  the resulting production changes, after removing temporary instrumentation.
- Existing isolated host regression tests may stay in `test/`, `tests/` and
  `scripts/`; they must not be compiled into or called by the normal firmware.
  The explicitly requested manual voice `test` command is a retained application
  feature, not temporary agent instrumentation. Do not remove it under this rule.
- Preserve the user's current code before experiments. Do not use the baseline
  backup branch for test development or overwrite it with experimental changes.
- This policy does not authorize automatic compilation, model installation,
  retraining or firmware upload. Follow the user's validation instructions and
  report exactly which checks were actually performed.

## Keep past models out of Git pushes

- Treat `past_models/` as local-only on every existing branch and every new branch.
  Do not stage, commit, force-add, merge, cherry-pick, or push changes under that
  directory. Avoid broad staging commands such as `git add -A` when it is present.
- Before creating a branch or pushing one, inspect its base and all commits that
  would be sent to the remote for `past_models/` paths. If any outgoing commit
  contains those paths, stop the push and resolve it without deleting the local
  archives or rewriting shared history without explicit authorization.
- `AGENTS.md` and `.gitignore` cannot remove archives already tracked in Git or
  already present in branch history. Do not claim a branch is safe to push based
  only on an ignore rule; verify the outgoing commit history.

## Call flow and scheduling contracts

```text
main.setup -> control/flow_control.initializeFlowControl
  -> serial / LED / display-controller / OLED / model / Bluetooth initialization
  -> microphone capture initialization last

main.loop -> control/flow_control.updateFlowControl
  -> microphone service
  -> bounded serial parsing (when no partial binary packet)
  -> recognition results (when not recording)
  -> active command updates (when no partial binary packet)
  -> bounded Bluetooth mailbox update (paused during recording/manual voice test)
  -> microphone service again
  -> one display-controller step (when no partial binary packet)
  -> one queued serial text write attempt (outside recording)
  -> recorder progress
  -> short task yield

serial line -> executeCommand(keyword, arguments) -> registered command -> output/voice backend
I2S capture -> microphone controller -> recording OR voice test OR live recognition + quiet tracking
accepted recognition -> executeCommand("recognized", label) -> registered fan-out command
  -> executeCommand("voice", label) -> queued display frame
  -> executeCommand("ble_light", label) -> latest pending BLE intent -> BLE worker
quiet timeout -> executeCommand("foxz") -> FOXZ animation -> queued display frames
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
- LED, Display, Recording, VoiceTest, Log, Bluetooth and RecognizedVoice targets are independent. A command must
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
- Keep one I2S reader and one active PCM consumer. Before allocating a clip,
  pause recognition through the microphone controller. The recognizer must
  detach and free its rolling window and invalidate pending results. Keep the
  worker snapshot separate. The recorder owns its clip and frees it after
  the final PCM packet or on cancellation, failure or timeout. Restore the
  recognition window with fresh audio only after recording returns to idle.
- Preserve partial-recording-packet guards: display diagnostics and other
  application serial text must not be interleaved with an unfinished binary frame.

## Behavior and hardware contracts

- Normal confirmed voice phrases immediately display readable text on the OLED
  and queue matching external light-bar BLE actions through the recognized
  command adapter. They never invoke onboard LED commands. Manual serial LED
  commands remain independent; raw voice `test` remains OLED-only.
- Recognition dispatches accepted labels through `executeCommand("recognized", label)`.
  Do not include command-specific headers or call command implementation helpers
  from recognition code. The registered voice callback owns label formatting,
  quiet-timer activity notification, and queuing the display frame.
- Keep the `test` command's registration, wait/capture/LED state, timeouts,
  and result dispatch together in `commands/voice/voice_test.cpp`, as requested. Reuse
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
- Live acceptance is owned by `voice/voice_acceptance.cpp`, a portable decision
  filter fed by `voice_model.cpp`. Runtime B is `MIN_CONFIDENCE=0.37890625` and
  A is `SINGLE_RESULT_CONFIDENCE=0.8046875`, with margin >=0.15. Scores in [B,A]
  need two consecutive matching qualifying results; strictly above A needs one.
  These overrides come from the December 20 replay on an earlier model.
  Generated metadata retains its original 0.8 threshold. Do not edit model bytes/metadata
  to change acceptance. Retune when the model or actual cadence changes.
- On 2026-12-21 the user selected a 500 ms global post-dispatch command block
  after reviewing the replay tradeoffs. Keep `COMMAND_BLOCK_MS=0x01F4` (500 ms);
  this supersedes the earlier 250 ms calibration choice. It blocks every live
  command, including high-confidence results.
  Audio/inference continue; blocked results clear pending confirmation. The first
  command is not blocked at boot. Use uint32 elapsed time for millis wraparound.
  Full capture/recording lifecycle resets clear the filter; inference failures
  clear only pending confirmation, retaining duplicate/block state.
- Weak command scores clear pending evidence but do not rearm the same accepted
  label. An unmapped/reject label rearms same-label suppression. Preserve the
  production/mapping gates and the separate raw one-shot `test` behavior.
- Log actual confirmation counts and effective B/A, `block_ms`, `rearm=reject`.
  The existing `cooldown_ms` trace column now reports remaining block time before
  processing that result; reason `cooldown` identifies a blocked mapped result.
  Preserve the model -> command handler -> log adapter -> output backend path.
  See `docs/VOICE_ACCEPTANCE.md` for replay results and precision/recall tradeoffs;
  89.02% held-out event F1 is not a fresh board-accuracy or latency claim.
- Suppress serial prediction-result lines for unmapped/reject labels in both
  live recognition and `test`: `silence`, `noise`, and `unknown` have no command
  mapping. Keep their prediction state, acceptance rules, and OLED behavior;
  error/status diagnostics remain available. Do not add label-name lists to input.
- The old "Ahh!!" loudness command is permanently removed. Do not restore it as
  a fallback or diagnostic command. Loudness only supports quiet timing; five
  continuous seconds of quiet start the FOXZ animation. Foreground display
  commands rearm the timer with `setQuietDisplayTimer(true)`. Manual `dark`
  and `foxz` disarm it. Ambient sound alone must never wake a manually dark panel.
- Recognition runs locally on the ESP32. Audio transmission to the laptop is
  reserved for explicit dataset recording, not normal recognition.
- Preserve feature extraction, quantization, labels, and audio format unless
  the request includes coordinated training/export changes. The placeholder
  model is not a trained speech recognizer.
- Hardware is ESP32-C3, INMP441 (SD=GPIO5, SCK=GPIO6, WS=GPIO7, L/R=GND), and
  SH1106 128x64 OLED (SDA=GPIO3, SCL=GPIO4, address `0x3C`). Keep the SH1106-only
  driver and global native orientation (`DISPLAY_ROTATION = 0x00`). Preserve existing wiring configuration.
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
   runs native groups, including display transport/regions, flow scheduling,
   the voice test command, acceptance/blocking boundaries, and the voice logger.
5. For model/features or protocol changes, keep the sibling `voice_recog` project
   synchronized and use the relevant tests there when validation is requested.
6. Report actual checks, and distinguish source review, compilation, test runs,
   upload, and hardware observation. Never claim a check that was not performed.

## Shared serial output and opt-in voice decisions

- Produce ordinary serial text at its source. Use `queueSerialText` for complete
  text and `queueSerialFormat` for formatted output, including line endings.
  Errors may use direct Serial output. Keep binary PCM packets on the existing
  recording transport and preserve the partial-frame guards.
- `src/output/log.cpp` owns the eight-slot queue, storage copies, transport
  counters, TX space check and short-write retries. It has no application text
  or session formatting. Call it only on the main loop, never from a worker or ISR.
- `src/control/flow_control.cpp` schedules `updateLog()` once per eligible loop
  after the second microphone service and OLED step. Pause text transmission
  during recording. Ordinary output works without any active logging command.
- Detailed voice decisions retain the path `voice_model.cpp` ->
  `executeCommand("log", information)` -> `commands/voice/voice_log.cpp` -> shared queue.
  The command file owns `vlog`, `vstop`, `vstat`, trace markers, metadata,
  sequence numbers and trace drop accounting. Its update callback finalizes
  stopped traces after their last queued row drains. Enable serial trace focus
  only on successful start and release it once LOG_END enters the queue.
  Suppress new ordinary messages during focus without counting them as drops.
  Keep existing queued messages ahead of LOG_BEGIN. Mark relevant diagnostics
  such as vstat, voicestatus and stale-inference notices as SerialTextKind::Diagnostic.
  Keep binary recording and direct errors independent of the text filter.
- Preserve the live acceptance gates and default rejection-label serial silence.
  Only an explicitly enabled log session transmits reject-label prediction rows.
  Respect recording transport guards and report drops; logging must not change OLED timing.
- Normal serial capture uses PlatformIO's built-in `log2file` monitor filter,
  configured in `platformio.ini`. Opening the monitor saves received text to
  ignored `logs/device-monitor-<date-time>.log`. No standalone Python collector,
  automatic `vlog`/`vstop`, JSONL wrapping or automatic summary is required.
- Users send `vlog`/`vstop` manually for detailed decisions; `vstat` reports state.
  Stop a trace with `vstop` before closing the monitor. File recording continues
  for ordinary serial output until the monitor closes.
- Retired collector/tests and dependencies of historical diagnostics are stored
  only in `../voice_recog/artifacts/diagnostics/serial_log_migration_20261220_160241/`.
  Keep those historical tools reproducible without restoring an active collector
  to firmware `scripts/`. Old JSONL reports are historical evidence, not the new
  monitor's output format.

## Tested OLED transfer policy

- `include/output/display_config.h` contains the fixed 400 kHz I2C constant.
  The display controller hides during still transfers and animation entry.
  Keep the panel lit for subsequent animation frames, update only the combined
  old/new region and preserve the 16-byte transfer limit.
- The display controller scans the physical framebuffer in its scheduled prepare
  step, after microphone service. Command callbacks only queue work. New requests
  replace pending ones before scanning; do not scan/render repeatedly in input.
- Track conservative old/new nonzero bounds, including interrupted transfers, to
  clear shorter text correctly. Keep the single framebuffer. Mode changes and
  unknown RAM require a full refresh; preserve dark/full cancellation and retries.
- Benchmark environments, `dbench`, runtime display-policy setters and benchmark
  telemetry were removed on 2026-12-20. Do not recreate them from historical
  experiment documentation unless a new request explicitly requires them.
- Keep the manually invoked voice `test` command and host regression tests, as
  explicitly requested. Model validation keeps production Dense-quantization
  checks; optional synthetic/golden benchmark fixtures are no longer in firmware.
- The matched two-updates/second comparison reported no capture errors, but
  approximately 40 replacement requests/second produced capture errors across
  all tested policies. Preserve this limitation; do not claim arbitrary-load
  microphone safety or optical pixel correctness from I2C acknowledgements.
- Keep validation artifacts under sibling `voice_recog/artifacts/diagnostics/`
  with explicit output paths. No automatic future builds/uploads are authorized
  just because the OLED experiment included them.


## Independent Bluetooth light-bar integration

- See `docs/BLUETOOTH.md` for the connection contract, profile snapshot, laptop
  packet format, commands, validation and limitations. Reference light_control
  is read-only historical protocol/preset input, never a runtime dependency.
  Do not copy its website, voice engine, audio separator, or controller into ESP.
- `src/bluetooth/ble_transport.cpp` owns one NimBLE startup, shared command
  mailbox, status counters and the status packet. `laptop_link.cpp` owns the
  advertising server, music input and status characteristic. `light_bar_link.cpp`
  owns scanning, the light-bar client, SDK AES, GATT writes and the single radio
  worker. Keep cross-link music/status exchange through the transport. Song metadata
  uses v2 bounded chunks on its own characteristic; callbacks never draw on OLED. The
  portable `command_delivery.cpp` and `light_protocol.cpp` remain independent.
  Whole-program initialization and polling stay in flow_control.
- `commands/voice/recognized_voice.cpp` fans confirmed labels through the existing
  dispatcher to `voice` (immediate OLED) and `ble_light` (deferred external light).
  `commands/bluetooth/ble_light.cpp` contains thin command adapters, not radio operations.
  Keep raw `test`, `song`, `voice` and reject-label display paths free of BLE light actions.
- Keep recognition's 500 ms block separate from BLE's 650 ms settling timer.
  Latest different confirmed label replaces the pending intent and restarts its
  timer. Same pending label refreshes freshness without postponing delivery.
  No backlog; discard intents older than 5 s, including after reconnect. These
  timings were checked offline, not established by a live radio latency test.
- One optional BLE worker performs scanning, connection, discovery, GATT writes
  and palette-ACK waits; the existing one-worker recognition design is unchanged.
  BLE callbacks copy bounded POD only. Never call Serial, Wire, command dispatch,
  model inference or microphone polling from BLE callbacks/the radio worker.
  Main-loop BLE polling must remain bounded and preserve the second mic drain.
- Recording/manual voice-test transitions cancel pending and remaining in-flight
  command work using generation invalidation. An already transmitted packet
  cannot be recalled. Do not add serial radio debug output inside binary recording.
- Laptop music input is three bytes: version=1, mode=0..5, level=0..100.
  Use one latest sample, a 20 ms transmission limit and a 500 ms freshness limit;
  stale/disconnected input sends a neutral level once, never a fake beat or backlog.
  Laptop gain/EQ/separation belongs on the laptop, outside this firmware.
- Song metadata uses version-2 bounded title/artist packets plus matching-sequence
  one-byte progress packets (0..100, FF unknown). The laptop samples Windows media
  timeline at no more than one progress write per second. The song Display command
  owns the bar and updates only its physical OLED page while active; progress
  commands use a separate DisplayData target so voice/dark can replace the song.
  Song layout, scaled one-line marquee motion and ASCII-style bar belong in
  `animations/song.cpp`; the registered command remains a thin adapter. The
  separate `output/chinese/` adapter draws UTF-8 through U8g2 into the existing
  framebuffer. Its GB2312 font omits some traditional Chinese glyphs; preserve
  a visible fallback and keep BLE metadata valid UTF-8. Names are bounded to
  255 bytes per field by the version-2 packet format. Transfer
  only affected OLED pages and keep the original single framebuffer.
- Retain pinned NimBLE and SDK AES. Do not change the established wire format,
  gradient MULT acknowledgements or saved-profile power semantics casually.
  A successful GATT write is not optical readback. BLE allocation/init failure
  must leave voice/OLED available. Check actual heap/coexistence on hardware
  before making performance claims; firmware static size excludes runtime stacks.
- Host regressions live in test/native_ble and scripts/test_ble.ps1. Temporary
  timing sweeps/fixture-generation tools belong only on the experiment branch.
