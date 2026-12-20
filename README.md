# Voice command machine

PlatformIO/Arduino firmware for the Adafruit QT Py ESP32-C3 with an INMP441 I2S microphone and SH1106 128x64 OLED. The complete dataset/model/Windows workflow is in [the model project guide](../voice_recog/README.md).

## Retained branches

The checkout remains **`feature/voice-integer-fft`**. Firmware now contains only
**integer FFT with 64 Mel bands**; the alternate floating-point FFT backend was
removed. `main` contains the integrated current code, and
`backup/integer-fft-20261220` is the fresh backup. These are the three normal
branches; dedicated experiment branches retain isolated testing records. The existing float-trained detail64 model and training reference stay
unchanged. See [branch history and recovery archives](docs/BRANCHES.md) and
[the earlier display measurements](docs/OLED_PERFORMANCE.md). This consolidation
did not compile or upload firmware.

## Adopted detail64 model

The model and metadata are installed from
`../voice_recog/artifacts/training_runs/20261218_153321_4decb3/export`.
Its SHA256 is `54694083e18f22a4511786db7c4f29272fb11d3b4daf0b78040d33d4d7bbc247`.
The integer64 selection does not regenerate or reinstall model bytes or metadata.

- Model: 125,720 bytes, fully int8, 14 labels and unchanged OLED-only mappings.
- Input: `[1, 49, 64, 1]`, 3,136 int8 values. Feature extraction and cached rows
  each use 12,544 bytes of float storage; both sizes derive from `FEATURE_COUNT`.
- Audio/window: unchanged 16 kHz mono PCM16, one second, periodic Hann480,
  hop320, FFT512, Mel80-7600 Hz, natural log with a 1e-6 floor.
- Recognition windows advance by 320 samples (20 ms), while retaining one second
  of audio per window. This matches one feature-frame hop. The single worker
  schedules the latest window when free, so actual inference intervals may be
  longer than 20 ms; jobs are not queued without bound.
- Frontend: integer FFT is selected by default; the 64-band sparse Mel/power/log
  stage and normalization remain unchanged. Training still uses float32 radix-2.
  The integer path is numerically close, not bit-identical. Reference checks found
  no changed labels or mapped-command eligibility across 115 synthetic signals,
  140 held-out clips, and 1,111 rolling windows; changed quantized inputs differed
  by at most one level. Two unknown-label windows crossed the raw confidence
  threshold without becoming commands. See [the compatibility report](../voice_recog/artifacts/diagnostics/integer64_20261218_210355/REPORT.md).
  Those initial checks used a Python reference validated against an existing
  20-band C++ binary. The later OLED experiment also compiled the real 64-band
  implementation: all 115 native vectors and four wrapped cases passed, and
  cached/full integer64 features matched exactly. See the display test report.
- The old 624 ms result-age cutoff was measured for the earlier integer model.
  It is disabled pending new timing measurements. This does not establish a new
  latency bound or resolve any unmeasured performance issue.
- Tensor-arena budget remains the export's 98,304 bytes; the existing firmware
  ceiling is 150 KiB. The preceding float-board diagnosis measured 18,756 bytes
  of arena use and 65,812 bytes free heap. The integer64 OLED experiment measured
  18,756 arena bytes and 65,724 bytes free heap; final-image status is in its report.

The initial model update was source-only. The later user-authorized OLED work
included native builds, firmware uploads and board timing/recording checks.
Model bytes and installed metadata were preserved. These checks do not establish
live spoken-command accuracy. `voicestatus` now reports Mel bands, feature
count, and FFT selection alongside its existing allocation/timing diagnostics.
The performance reports below describe older models and remain historical.

## Behavior

- Serial dispatches one command per line: the first word is its keyword and the remaining text is its argument string. Individual command files remain self-registering.
- The flow controller owns initialization and runtime scheduling; OLED transfers advance in small steps between microphone service calls.
- The microphone retains startup background-peak calibration, the current 10x loud threshold and the five-second quiet display timeout.
- A trained TFLite Micro model handles voice recognition; loudness detection only manages the quiet display timeout. **Accepted voice phrases only print text on the OLED. They never invoke LED commands**, including the phrases "light on" and "light off".
- Serial LED commands remain explicit manual commands. Voice display is a separate Display-target handler.
- Dataset capture uses the same LED command handler: `on` during capture, then `off` when the 16,000 samples are complete or capture fails/is cancelled. Manual `on` stays steadily lit. The recorder leaves the LED off after capture; USB transfer happens afterward.
- Live recognition uses B=37.890625%, A=80.46875% and margin >=0.15: two consecutive matching qualifying results are required through A, or one strictly above A. Every accepted command starts a 250 ms global block; blocked results do not accumulate confirmations. Same-label suppression rearms on a reject label. See [calibration and tradeoffs](docs/VOICE_ACCEPTANCE.md).
- Accepted recognition uses `executeCommand(prediction.command, prediction.label)`. The registered `voice` callback receives the label, resets quiet tracking, and queues OLED text through the existing argument-taking handler API.
- No audio is sent anywhere during normal recognition. Explicit serial `record label [number]` requests capture one second from the board microphone for USB dataset collection.
- The adopted real-data detail64 model is installed in the firmware source. Its 92.9% desktop test result does not establish ESP32 accuracy or timing.

## Modules

| Location | Purpose |
| --- | --- |
| `src/input/audio_capture.cpp` | Sole I2S owner; nonblocking mono PCM16 capture |
| `src/control/microphone_control.cpp` | Fan-out to recording/inference and existing peak/quiet detection |
| `src/input/serial_input.cpp` | Splits each serial line into a keyword and argument string, then calls the dispatcher |
| `src/control/commands.cpp` | Dispatches registered commands and updates each active target |
| `src/commands/led.cpp` | Registers both manual LED commands: `on` turns it steadily on and `off` turns it off |
| `src/control/flow_control.cpp` | Owns initialization order and schedules audio, serial, commands, display, and recording |
| `src/output/display_control.cpp` | Queues display requests, advances one chunk, replaces old work, and defers retries |
| `src/output/monitor.cpp` | Initializes the rotated SH1106 and performs one bounded, checked hardware operation |
| `src/commands/record_*.cpp` | Registered recording start/stop/status handlers; argument validation and calls into the recorder |
| `src/voice/recording.cpp` | Bounded clip capture, packet transmission, cancellation and errors |
| `include/input/recording_protocol.h` | Explicit LE header encoding and CRC32 |
| `src/voice/voice_features.cpp` | Portable log-mel frontend matching Python |
| `src/voice/voice_model.cpp` | TFLM initialization, audio snapshots, inference worker and validation |
| `src/voice/generated/voice_model_data.cpp` | Adopted detail64 model bytes and matching metadata |
| `src/commands/display_voice.cpp` | Readable recognized-phrase display, Display target only |
| `scripts/test_recording.ps1` | Seven native test groups; compilation runs only when requested |

## Wiring

INMP441 VDD=3.3V, shared GND, SD=GPIO5, SCK=GPIO6, WS=GPIO7, L/R=GND. OLED SDA=GPIO3, SCL=GPIO4, I2C address `0x3C`. Audio contract: 16 kHz mono signed16 LE, 16,000 samples per clip; I2S reception uses 32-bit stereo slots with left input selected.

## Build and tests when requested (PowerShell)

```powershell
Set-Location 'C:\Users\Gary Liu\Desktop\voice_cmd_machine'
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run
.\scripts\test_recording.ps1 -Compiler 'C:\Program Files\mingw64\bin\g++.exe'
```

The pinned TFLM dependency is `spaziochirale/Chirale_TensorFLowLite@2.0.0`, built from source for the C3. The first dependency build takes longer than incremental builds. The runtime registers only Conv2D, DepthwiseConv2D, AveragePool2D, FullyConnected, Reshape and Softmax. Do not substitute a general Python/PC recognizer.

For hardware upload, monitoring, recording commands, training, feature parity tests, model installation and the complete hardware checklist, follow [../voice_recog/README.md](../voice_recog/README.md). Close the serial monitor before running the dataset collector; both use the same native USB port.

## Control flow and segmented OLED updates

`main.cpp` only delegates to `initializeFlowControl()` and `updateFlowControl()`.
Public controller declarations live under `include/control/`; individual command
implementations remain under `src/commands/`.

Initialization starts serial, LED, display-controller state, the OLED, and the
voice model before starting microphone capture. This keeps slow startup work from
filling the I2S DMA queue before the scheduler can service it.

Each runtime pass services the microphone, processes up to 64 serial bytes,
polls recognition when recording is inactive, and updates active commands. It
services the microphone again before advancing one display step, then progresses
the recorder and yields briefly. Tasks that can print serial diagnostics wait
while a binary recording packet is only partially transmitted.

Display commands draw their content and request a frame instead of uploading it
synchronously. The display controller hides the panel, sends at most 16 pixel
bytes per pass, and restores RAM display mode/power only after the frame completes.
The driver explicitly sets page and column for every chunk, making a failed chunk
safe to retry without shifting pixels. Healthy chunk wire time is approximately
2.1 ms at the current 100 kHz I2C speed; a fault can still consume the configured
I2C timeout. Three failed attempts at one step terminate the update; attempts are
separated by scheduling passes and a short nonblocking retry interval.

A newer request replaces pending work. `dark` and `full` cancel an unfinished
frame, and a replacement frame restarts at offset zero. No old completion can
turn the screen on after `dark`. Short mode arrays are copied; the existing
1,024-byte graphics buffer is reused without allocating another framebuffer.
The panel remains hidden during a frame transfer, so the blank interval includes
the intervening audio/serial work. Text, images, grids, and recognized phrases all
use this path and retain the global 180-degree orientation.

The display controller owns progress/retries, the output driver owns I2C details,
and the flow controller owns when each module runs. Future features should follow
these boundaries; see [AGENTS.md](AGENTS.md).

## One-shot voice test

Send `test` followed by Enter. The command waits one second with the LED off,
then turns the LED on while collecting exactly 16,000 mono PCM16 samples from
the existing microphone stream. The LED turns off at capture completion, before
feature extraction and inference. The single best label is sent through
`executeCommand("voice", label)` to the OLED, bypassing live confidence, margin,
and repeated-confirmation checks. `unknown`, `silence`, and `noise` are also shown as
explicit diagnostic results. Serial result lines report scores and processing
time only for command-mapped labels. `silence`, `noise`, and `unknown` predictions
do not produce result lines in live recognition or `test`; errors/status output
remain available.

`src/commands/voice_test.cpp` contains registration, the nonblocking wait,
capture state, LED indication, timeouts, and result dispatch. Its existing
`CommandHandler` update callback is advanced by `updateCommands()` in the normal
flow loop. A separate `VoiceTest` target keeps recording/status commands from
replacing that callback. `include/commands/voice_test.h` only exposes the shared-PCM
and capture-error hooks used by the microphone controller. The model reuses its
existing ring, snapshot, feature cache, and single worker; no
second I2S reader, extra PCM buffer, or laptop audio transfer is added. Live
recognition and quiet tracking pause during the test, then resume with fresh
recognition audio. Dataset recording and a serial voice test cannot start over
each other. Capture errors and timeouts end the session and release its LED.

The new native regression source covers scheduling, exact sample count, LED
lifetime, raw-label display, recording exclusion, and failure cleanup. It has not
been compiled or run as part of this change.

## Recording command flow

Serial input collects one line, splits its first word from the remaining argument string, and calls `executeCommand(keyword, arguments)`. Press Enter (CR or LF) to dispatch. A command without arguments receives `nullptr`. For example, `record light_on 7` calls `executeCommand("record", "light_on 7")`. Send independent commands on separate lines; `on off` is one `on` request with argument text `off`. Partial lines continue across scheduling passes, and oversized lines are rejected as a whole. Serial has no recording-command name checks or separate dispatcher. Partial binary-packet protection remains in place.

The laptop collector's existing `record label [number]` request uses this same path. `record_start.cpp` validates the argument string before calling `recording_start()`; registered `stoprecord` and `recordstatus` commands call the matching recorder APIs. Internal calls keep using the same dispatcher. Argument strings are consumed synchronously and the recorder copies the label it retains. A bare `record` still prints usage because a label is required.

Recording start/error immediately calls `microphonePauseRecognitionForRecording()`.
The microphone controller delegates to `voice_model_pause_for_recording()`, which
resets recognition audio and invalidates old predictions once per pause, including
results from an inference still running. Fresh audio resumes recognition after
recording is no longer busy. No empty audio call is used as a lifecycle signal.

## Recording protocol V1

Packets use an explicitly encoded 24-byte LE header, corresponding to Python `<8sBBHIII>`:

| Offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 8 | `VCREC1\r\n` magic |
| 8 | 1 | version=1 |
| 9 | 1 | type: BEGIN=1, PCM=2, END=3, ERROR=4 |
| 10 | 2 | payload length, at most 1024 |
| 12 | 4 | recording ID |
| 16 | 4 | sequence (BEGIN=0, then increases) |
| 20 | 4 | IEEE CRC32 over header bytes8..19 followed by payload |

BEGIN is UTF-8 JSON containing label, sample number, rate, sample count, channels, bits, byte order, format and window duration. PCM contains raw signed16 LE samples. END JSON includes total sample count and CRC32 of the entire PCM clip. ERROR JSON reports the reason for aborting. The receiver also verifies requested label/number, strict metadata, sequence continuity, exact byte count and total checksum before saving a unique WAV. Log text can occur between frames; output is gated while a binary frame is partially transmitted. No clip is saved on a partial, corrupt or incomplete transfer.

## Runtime status and retained regression checks

`voicestatus` reports model initialization, production metadata, tensor-arena use,
window stride/age limit, feature dimensions, FFT selection, CPU speed and heap.
The runtime still validates the FlatBuffer, tensor shapes, quantization, arena
budget, command mappings and compatibility with the pinned Dense operator.

The manual `test` command and host regression tests remain available. Native
feature readers extract PCM features for numerical checks; they no longer run
host timing loops. Feature-cache tests retain exact-output and frame-reuse
assertions. Validation must still be explicitly requested before compiling.

Benchmark build environments, `dbench`, alternate runtime display-policy setters,
benchmark-only telemetry and optional startup golden-fixture execution were
removed. The old experiment programs and pre-cleanup source are preserved in
[the historical source archive](../voice_recog/artifacts/diagnostics/benchmark_cleanup_20261220_161744/source_before_cleanup.zip).
Earlier reports in `docs/` describe archived experiments, not available commands
in this checkout. Current OLED measurements are in [the display results](docs/OLED_PERFORMANCE.md).

## Serial file logging and opt-in voice diagnosis

PlatformIO's built-in `log2file` filter is enabled in `platformio.ini`. Opening the
normal serial monitor automatically saves received serial text to:

```text
logs/device-monitor-<date-time>.log
```

The monitor prints the full save path when it opens. Each launch normally creates
a new timestamped text log; `logs/` is ignored by Git. There is no separate Python
collector to start, and this is a host setting that needs no firmware upload.

From this project directory, open the monitor using PlatformIO's Monitor button
or its terminal command:

```powershell
pio device monitor
```

Then send one command per line:

```text
vlog
vstat
vstop
```

`vlog` enables detailed live voice decisions, `vstat` reports the trace state,
and `vstop` stops and drains it. These commands are manual: the monitor does not
send them automatically. Send `vstop` before closing the monitor with Ctrl+C.
Ordinary serial output continues to be saved until the monitor closes. If the
monitor was closed while a trace was enabled, check `vstat` when reconnecting;
stop that session before starting another. Close the monitor before dataset
recording or upload so another tool can use COM13.

The firmware path is unchanged:

```text
voice_model.cpp -> executeCommand("log", information)
  -> commands/voice_log.cpp -> output/log.cpp
  -> USB serial -> PlatformIO log2file -> computer text log
```

`output/log.cpp` copies single-line messages into eight fixed queue slots and
attempts one complete serial line per update when TX space is available. It
retains recording transport guards, sequence numbers, drop counts and deferred
stop/drain handling. It has no filesystem or PCM buffer. Other modules can use
`executeCommand("log", "temperature,23.5")`; the command adapters use the
independent `Log` target. No prediction-polling observer was added.

Detailed voice rows include labels, confidence/margin, confirmation counts, the
blocking gate, audio-window end/age, feature/inference time, newly computed rows,
duplicate state and capture epoch. `cooldown_ms` reports remaining block time
before that result; `cooldown` identifies blocked mapped predictions. An
accepted result means command dispatch, not optical display completion. Failed,
stale or invalidated jobs may only appear in existing rate-limited error text.
Reject-label results remain suppressed outside an enabled trace.

Live recognition needs two matching qualifying results from B=37.890625% through
A=80.46875%, or one strictly above A. Margin >=0.15, mapping, duplicate and the
250 ms global block checks apply. VLOG_CONFIG reports the effective runtime
thresholds rather than the original exported 0.8 threshold. File capture does not change those rules. Do not use `test` or dataset
recording when diagnosing the normal live path, as they intentionally pause it.

Files contain received serial text, including `LOG_BEGIN`/`LOG`/`LOG_END` records;
they are not JSONL and no automatic summary is produced. Logs can contain other
status/error text. Missing end markers, sequence gaps and drop counters are
useful when reviewing an interrupted session. The native command/output
regression remains in `scripts/test_recording.ps1`; it is independent of the
retired Python collector.

## Faster OLED updates

Normal firmware now defaults to 400 kHz I2C and uploads the bounded region covering
old and new screen content. It keeps 16-byte steps interleaved with microphone
service and uses the existing single graphics buffer. Shorter text clears the
old text; modes, failed/partial updates and replacement requests remain handled.
Unknown/mode-controlled RAM is refreshed fully before normal partial updates.

`output/display_config.h` holds the fixed 400 kHz clock. The controller always
uses partial uploads with brief hiding: keeping the display on saved only about
1 ms and did not receive a confirmed physical visual check. An I2C acknowledgement
alone cannot confirm pixels.

[Measured comparison and limitations](docs/OLED_PERFORMANCE.md): typical warmed
text command-to-acknowledgement time fell from about 302 ms to 60 ms under a
matched two-updates-per-second workload. That run had no reported capture errors;
artificial ~40 requests/second replacement stress still caused capture errors.
Benchmark environments, commands, policy switches and dedicated timing scripts
have been removed from this checkout. Historical results and source backups are
retained for reference; no benchmark code is needed for the selected behavior.
