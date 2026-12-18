# Voice command machine

PlatformIO/Arduino firmware for the Adafruit QT Py ESP32-C3 with an INMP441 I2S microphone and SH1106 128x64 OLED. The complete dataset/model/Windows workflow is in [the model project guide](../voice_recog/README.md).

## Retained branches

The checkout remains **`feature/voice-integer-fft`**. Its current detail64 update
uses **float32 FFT** (`VOICE_FIXED_FFT=0`) to match the adopted training frontend;
the branch name does not describe this new model configuration. The original
integer settings remain in Git history. No branches were switched for this update.
See [branch history](docs/BRANCHES.md) for the older variants.

## Adopted detail64 model

The model and metadata are installed from
`../voice_recog/artifacts/training_runs/adopted_detail64_20261218/export` using the
existing installer and that export's `commands_config.json`.

- Model: 125,720 bytes, fully int8, 14 labels and unchanged OLED-only mappings.
- Input: `[1, 49, 64, 1]`, 3,136 int8 values. Feature extraction and cached rows
  each use 12,544 bytes of float storage; both sizes derive from `FEATURE_COUNT`.
- Audio/window: unchanged 16 kHz mono PCM16, one second, periodic Hann480,
  hop320, FFT512, Mel80-7600 Hz, natural log with a 1e-6 floor.
- Frontend: the existing float32 radix-2 path matches the adopted trainer's
  coefficient precision and ordered sparse Mel sums. Integer FFT parity for
  this model has not been checked, so integer FFT is not selected by default.
- The old 624 ms result-age cutoff was measured for the earlier integer model.
  It is disabled pending new timing measurements. This does not establish a new
  latency bound or resolve any unmeasured performance issue.
- Tensor-arena budget remains the export's 98,304 bytes; the existing firmware
  ceiling is 150 KiB. Actual tensor allocation and free RAM are unverified.

Per the latest scope, this update includes no smoke test, firmware/native build,
upload, or live hardware checks. Model checksum, installed metadata, and source
contract consistency were checked. `voicestatus` now reports Mel bands, feature
count, and FFT selection alongside its existing allocation/timing diagnostics.
The performance reports below describe older models and remain historical.

## Behavior

- Serial dispatches one command per line: the first word is its keyword and the remaining text is its argument string. Individual command files remain self-registering.
- The flow controller owns initialization and runtime scheduling; OLED transfers advance in small steps between microphone service calls.
- The microphone retains startup background-peak calibration, the current 10x loud threshold and the five-second quiet display timeout.
- A trained TFLite Micro model handles voice recognition; loudness detection only manages the quiet display timeout. **Accepted voice phrases only print text on the OLED. They never invoke LED commands**, including the phrases "light on" and "light off".
- Serial LED commands remain explicit manual commands. Voice display is a separate Display-target handler.
- Dataset capture uses the same LED command handler: `on` during capture, then `off` when the 16,000 samples are complete or capture fails/is cancelled. Manual `on` stays steadily lit. The recorder leaves the LED off after capture; USB transfer happens afterward.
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

For hardware upload, monitoring, recording commands, training, feature parity tests, model installation and the complete hardware checklist, follow [../voice_recog/README.md](../voice_recog/README.md). Close the serial monitor before running the collector; both use the same native USB port.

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
`executeCommand("voice", label)` to the OLED, even below normal live confidence
or confirmation thresholds. `unknown`, `silence`, and `noise` are also shown as
explicit diagnostic results. Serial output reports the score and processing time.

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

## Memory and hardware status

The inference arena is dynamically allocated only when a model is present and accepted. The default budget is 96 KiB, with a hard limit of 150 KiB. Two PCM windows, feature/FFT workspace and a worker stack are additional allocations; recording temporarily adds 32,000 bytes. Boot diagnostics print actual tensor allocation/free heap, and predictions print timings. Static build RAM is not total runtime RAM.

Historical verification before the control-layer redesign: all 44 Python tests and all four original native firmware groups passed; the actual 8,016-byte generated int8 model also built successfully for the C3 and the original placeholder source/build was restored. The final generated-model build used 465,523 bytes of application flash; the restored default firmware used 457,259 bytes. Both used 20,548 bytes of static RAM. See [the verification report](../voice_recog/VERIFICATION.md) for commands and limits.

The authorized December 2026 performance experiments now supersede the earlier
source-only control-layer status. Firmware branch `feature/voice-integer-fft`
selects a fixed-point FFT, overlapping feature cache, 100 ms window stride and
one worker. All six native workflow groups, cache tests and 53 Python tests pass.
The corrected synthetic model was uploaded and passed eight exact network
vectors plus a frontend fixture within one quantization step. Its board stress
run achieved 74 ms median processing age / 83 ms p95, with zero reported I2S or
display errors and three CRC-valid recordings. Complete spoken-command latency,
visual pixel correctness and trained speech accuracy are separate, unmeasured claims.

The original source is preserved on `backup/voice-latency-20261213`. See
[the final experiment report](docs/LATENCY_EXPERIMENTS.md) for all six comparisons,
memory, the Dense quantization compatibility fix, reproduction commands, artifact
locations, and final normal-firmware restoration status. The default generated
model remains the user's original empty placeholder; train and install a real
model before expecting spoken commands.

Final normal upload and placeholder verification passed on COM13: 461,373 bytes
application flash, 20,756 bytes static RAM, 277,536 bytes free runtime heap.
A final OLED stress/CRC-recording check passed with no reported capture/display
errors. The original generated source was restored byte for byte; diagnostic
fixtures were removed. See the report for numerical checks and cold/reset costs.

## Incremental feature-cache experiment

The `experiment/voice-incremental` branch adds `voice/voice_window.*` for fixed-grid
PCM snapshots and `voice/voice_feature_cache.*` for worker-owned feature reuse.
Microphone capture still only copies PCM; no FFT is performed on the main loop.
The ring retains one additional 320-sample hop (640 bytes), so aligning a snapshot
backward by up to 319 samples never reads overwritten audio. Window boundaries
align to the existing 20 ms feature grid and the model's one-second/49x64 input
contract is unchanged.

A cached window advanced by 200 ms computes 10 new rows and reuses 39, while a
100 ms advance computes 5 new rows. Cold windows, resets, or advances of at least
980 ms compute all 49 rows. Recording/error epochs invalidate the worker cache.
This optimization therefore does not solve a compute bottleneck whose windows
advance by more than the available overlap; it must be evaluated on the board.
`BENCH` logs include `cache_frames` to distinguish warm and cold work.

Native checks: `scripts/test_feature_cache.ps1 -Compiler <path-to-g++>` verifies
bit-exact full/cached output, irregular capture chunks, wraparound, resets/gaps,
invalid inputs, and reports host-only timings. Existing native/Python parity
checks remain applicable. See `docs/INCREMENTAL_EXPERIMENT.md` for observed
results and memory/measurement limits.

## Integer FFT algorithm experiment

`experiment/voice-fixed-fft` selects `VOICE_FIXED_FFT=1` by default after native
numerical checks. Define `VOICE_FIXED_FFT=0` for the original floating FFT. The
integer backend uses Q30 audio/FFT values, Q31 window/twiddle coefficients and
64-bit products, scales down each FFT stage, then restores the original FFT
amplitude before unchanged mel/power/log processing. It uses the same 10,636-byte
extractor workspace. It is an approximation within the existing tested feature
tolerances, not a bit-identical replacement: real speech accuracy remains untested.
See `docs/FIXED_FFT_EXPERIMENT.md` and `scripts/test_fixed_features.py`.
