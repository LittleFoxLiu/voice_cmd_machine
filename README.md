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

The firmware source uses [adopted_detail64_20261218](../voice_recog/artifacts/training_runs/adopted_detail64_20261218/export).
Its [desktop test](../voice_recog/artifacts/training_runs/adopted_detail64_20261218/evaluation/int8_test_report.md)
scored 130/140 (92.9%) across 14 labels from one speaker. Compare
`VLOG_MODEL` with [the generated metadata](src/voice/generated/model_metadata.json)
to identify the model on the board.

The [continuous replay comparison](docs/VOICE_ACCEPTANCE.md) kept the current
thresholds and 500 ms block. Unknown speech remains a concern. On ten newer
`unknown` clips, nine top predictions were commands. The replaced December 21
export remains in `../voice_recog/artifacts/past_models/20261221_032850_863c2feaa19d_ca5294/export`.

- The fully int8 model occupies 125,720 bytes and has 14 labels. Eleven labels
  map to the `voice` display command. The firmware routes confirmed live results
  to a separate Bluetooth adapter when it recognizes the label.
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
  The integer path is numerically close, not bit-identical. Reference checks on the earlier `54694083` checkpoint found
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
- The export allows 98,304 bytes for the tensor arena. The C3 firmware caps the
  runtime allocation at 24,576 bytes so Bluetooth can start. On December 22 the
  board reported 18,756 bytes used with the selected model. Check `voicestatus`
  after changing models. With BLE initialized and no peers connected, live
  recognition left 19,392 free bytes. The recorder can allocate a 32,000-byte
  clip once recognition releases its rolling window.

The OLED and timing experiments used earlier firmware. Use `voicestatus` to
check the running model's allocation, feature dimensions and FFT settings.

## Behavior

- Serial dispatches one command per line: the first word is its keyword and the remaining text is its argument string. Individual command files remain self-registering.
- The flow controller owns initialization and runtime scheduling; OLED transfers advance in small steps between microphone service calls.
- The microphone retains startup background-peak calibration, the current 10x loud threshold and a five-second quiet timer that starts the FOXZ animation.
- TFLite Micro handles recognition. Loudness controls the quiet display timeout. Voice phrases never operate the onboard LED.
- Serial LED commands remain explicit manual commands. Voice display is a separate Display-target handler.
- Dataset capture uses the same LED command handler: `on` during capture, then `off` when the 16,000 samples are complete or capture fails/is cancelled. Manual `on` stays steadily lit. The recorder leaves the LED off after capture; USB transfer happens afterward.
- Live recognition uses B=37.890625%, A=80.46875% and margin >=0.15: two consecutive matching qualifying results are required through A, or one strictly above A. Every accepted command starts a 500 ms global block; blocked results do not accumulate confirmations. Same-label suppression rearms on a reject label. See [calibration and tradeoffs](docs/VOICE_ACCEPTANCE.md).
- On acceptance, `executeCommand("recognized", prediction.label)` dispatches `voice` immediately to reset the quiet timer and request OLED text. For supported labels it also dispatches `ble_light` to start the independent 650 ms settling timer.
- No audio is sent anywhere during normal recognition. Explicit serial `record label [number]` requests capture one second from the board microphone for USB dataset collection.

## Modules

| Location | Purpose |
| --- | --- |
| `src/input/audio_capture.cpp` | Sole I2S owner; nonblocking mono PCM16 capture |
| `src/control/microphone_control.cpp` | Routes PCM to the active consumer and tracks quiet time |
| `src/input/serial_input.cpp` | Splits each serial line into a keyword and argument string, then calls the dispatcher |
| `src/control/commands.cpp` | Dispatches registered commands and updates each active target |
| `src/commands/led/led.cpp` | Registers both manual LED commands: `on` turns it steadily on and `off` turns it off |
| `src/control/flow_control.cpp` | Owns initialization order and schedules audio, serial, commands, display, and recording |
| `src/output/display_control.cpp` | Queues display requests, advances one chunk, replaces old work, and defers retries |
| `src/output/monitor.cpp` | Initializes the SH1106 and performs one bounded, checked hardware operation |
| `src/commands/recording/record_*.cpp` | Registered recording start/stop/status handlers; argument validation and calls into the recorder |
| `src/voice/recording.cpp` | Bounded clip capture, packet transmission, cancellation and errors |
| `include/input/recording_protocol.h` | Explicit LE header encoding and CRC32 |
| `src/voice/voice_features.cpp` | Integer FFT and log-mel frontend checked against the float32 trainer |
| `src/voice/voice_model.cpp` | TFLM initialization, audio snapshots, inference worker and validation |
| `src/voice/generated/voice_model_data.cpp` | Adopted detail64 model bytes and matching metadata |
| `src/commands/display/display_foxz.cpp` | Registers the `foxz` start and update callbacks |
| `src/animations/foxz.cpp` | Draws the pixel logo and manages its movement |
| `src/commands/display/display_voice.cpp` | Readable recognized-phrase display, Display target only |
| `src/commands/display/display_song.cpp` | Starts the song animation and accepts progress commands |
| `src/animations/song.cpp` | Scaled one-line song/artist marquee and ASCII-style progress bar |
| `src/output/chinese/chinese_text.cpp` | U8g2 UTF-8 Chinese font adapter for song lines |
| `src/commands/voice/recognized_voice.cpp` | Routes accepted labels to display and supported light actions |
| `src/commands/voice/wake_command.cpp` | Shows ready, keeps a two-second wake opportunity, and dispatches confirmed commands |
| `src/bluetooth/ble_bridge.cpp` | Main-loop command settling and BLE API |
| `src/bluetooth/ble_transport.cpp` | Shared BLE startup, command mailbox and status exchange |
| `src/bluetooth/laptop_link.cpp` | Laptop music and v2 song-info service, connection and notifications |
| `src/bluetooth/light_bar_link.cpp` | Light-bar discovery, GATT writes and radio worker |
| `src/bluetooth/light_protocol.cpp` | Light-bar packets and version-2 song metadata decoding |
| `src/commands/voice/voice_log.cpp` | Controls detailed voice traces |
| `src/diagnostics/` | Tracks errors and checks subsystem progress without triggering recovery |
| `src/commands/diagnostics/` | Registers diagnostic queries on an independent command target |
| `src/output/log.cpp` | Queues serial text and retries partial writes |
| `scripts/test_recording.ps1` | Native regression groups, compiled only on request |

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

Startup initializes serial, the LED, the display, the model and Bluetooth
before microphone capture. Each loop services the microphone, reads up to
64 serial bytes, polls live recognition when available, updates active commands
and services the BLE mailbox. The second microphone service precedes one OLED
step and a diagnostic tick. Outside recording, up to one error enters the shared
serial queue before its usual write attempt. Recording progress and a brief yield follow.
A partially transmitted recording packet defers operations that can print text.

Display commands draw into the single 1,024-byte framebuffer. The controller
combines the old and new content bounds and transfers up to
16 pixel bytes per pass at 400 kHz. Each chunk sets its own page and column.
Three failed attempts at one step terminate the update. Retries run on later
passes after a short interval.

A replacement frame includes areas touched by interrupted transfers. `dark`
and `full` cancel unfinished frames. The next drawn frame after either mode
refreshes the entire display because the previous RAM contents are uncertain.
The panel hides during still transfers and the first animation frame.
Text, images, song details, and recognized phrases all
use the native orientation set globally in `initializeDisplay()` (`DISPLAY_ROTATION = 0x00`).

The display controller owns progress/retries, the output driver owns I2C details,
and the flow controller owns when each module runs. Future features should follow
these boundaries; see [AGENTS.md](AGENTS.md).

## Spotify song display

The optional Windows sender is `laptop_ble/spotify_music.py`. It reads the playing
Spotify title/artist and playback progress from Windows media controls, plus
the default speaker level from loopback audio. Install `laptop_ble/requirements_spotify.txt` and run
`python laptop_ble/spotify_music.py` after uploading firmware with the version-2
BLE song characteristic. The music level still uses protocol version 1.
See [docs/BLUETOOTH.md](docs/BLUETOOTH.md) for packet details and limitations.
For a local display check, enter `song Title|Artist`, then `songprogress 50`
on serial. The title uses 10x13 cells and the artist uses 7x10 cells; both scroll on one line when too wide. `NOW PLAYING` sits at the top right; progress uses
`[#########---------]` style text. Changed rows are transferred in bounded steps.

## FOXZ idle animation

After five continuous seconds of quiet, the microphone controller dispatches
`foxz`. Send `foxz` over serial to start it immediately. The 38 by 11 pixel
wordmark bounces diagonally off all four edges. It requests a frame at most
once every 80 ms and waits for the previous upload to finish. The OLED stays
lit between animation frames.

A voice result or another foreground display command replaces the logo and
restarts the quiet timer. `dark` cancels motion and keeps the panel off until
another display command. LED and logging commands leave the animation alone.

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

`src/commands/voice/voice_test.cpp` contains registration, the nonblocking wait,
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

Before allocating a 32,000-byte clip, the recorder calls
`microphonePauseRecognitionForRecording()`. The recognizer detaches and frees
its 32,640-byte rolling window and invalidates pending predictions. An in-flight
inference can finish on its own snapshot. The microphone controller continues
draining I2S during USB transmission.

The recorder frees the clip after the final PCM packet, on cancellation, or
on error or timeout. The END packet only needs the sample count and checksum.
Once recording is idle, recognition allocates a fresh window on the next audio
input and collects one second of new samples. If the allocation fails it logs
the problem and retries once per second. No restart is required between clips.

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

## Firmware diagnostics

Enter `errorstatus` for totals, `errorlast` for the latest event, `errorclear` to
clear diagnostic history, or `systemstatus` for current subsystem activity.
The [diagnostics guide](docs/DIAGNOSTICS.md) lists error numbers, thresholds,
serial behavior and limits. An age warning alone never rejects a prediction.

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
PlatformIO saves the text it receives until the monitor closes. If the
monitor was closed while a trace was enabled, check `vstat` when reconnecting;
stop that session before starting another. Close the monitor before dataset
recording or upload so another tool can use COM13.

During `vlog`, the serial monitor and its file show detailed voice trace rows,
trace markers, `vstat`, `voicestatus`, explicit diagnostic replies and direct
protocol errors. Automatic error lines wait until trace focus ends.
The firmware suppresses ordinary output, including duplicate voice summaries,
OLED acknowledgements, microphone updates and BLE status text. Those messages
do not occupy queue slots, increase drop counts or replay later. The commands
themselves still run. Text already queued before `vlog` drains before `LOG_BEGIN`.
Normal output resumes after `LOG_END` in the serial stream.

```text
ordinary status -> queueSerialText / queueSerialFormat -> output/log.cpp
voice_model.cpp -> executeCommand("log", information)
                -> commands/voice/voice_log.cpp -> output/log.cpp
flow_control.cpp -> updateLog() -> USB serial -> PlatformIO log2file
```

The shared queue holds eight entries of up to 224 bytes each, including line
endings. Each eligible loop checks USB space and tries one write. Short writes
resume from the unsent byte. Recording pauses the queue until the binary transfer
ends. Startup failures, critical audio cleanup failures and `LOG_ERROR`
responses can still print directly and may appear before older queued text.

`vstat` reports shared queue occupancy in `pending`, trace counts in `received`
and `dropped`, and ordinary messages rejected since boot in `message_drops`.
Long stalls can fill the queue. `vlog` needs four free slots for its opening
records. If it reports `LOG_ERROR,queue_full`, let the queue drain before retrying.
Wait for `LOG_END` after `vstop` before closing the monitor.

Detailed voice rows include labels, confidence/margin, confirmation counts, the
blocking gate, audio-window end/age, feature/inference time, newly computed rows,
duplicate state and capture epoch. The `duplicate` field describes the gate before
dispatch. A newly accepted label reports zero. `cooldown_ms` reports remaining block time
before that result; `cooldown` identifies blocked mapped predictions. An
accepted result means command dispatch, not optical display completion. Worker failures and old live results can generate rate-limited diagnostics.
An invalidated job need not generate a trace row.
Reject-label results remain suppressed outside an enabled trace.

Live recognition needs two matching qualifying results from B=37.890625% through
A=80.46875%, or one strictly above A. Margin >=0.15, mapping, duplicate and the
500 ms global block checks apply. VLOG_CONFIG reports the effective runtime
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

`output/display_config.h` holds the fixed 400 kHz clock. The controller hides
during still-image uploads. Only consecutive animation frames skip blanking. An I2C acknowledgement
alone cannot confirm pixels.

[Measured comparison and limitations](docs/OLED_PERFORMANCE.md): typical warmed
text command-to-acknowledgement time fell from about 302 ms to 60 ms under a
matched two-updates-per-second workload. That run had no reported capture errors;
artificial ~40 requests/second replacement stress still caused capture errors.
Benchmark environments, commands, policy switches and dedicated timing scripts
have been removed from this checkout. Historical results and source backups are
retained for reference; no benchmark code is needed for the selected behavior.


## Bluetooth light-bar control

Confirmed voice commands keep their immediate OLED output and queue the matching
external light-bar action. The latest different command must settle for 650 ms
before BLE transmission; recognition retains its separate 500 ms block. The
manual voice `test` command still only displays its prediction.

The ESP advertises `VoiceCmd-ESP32` for laptop music levels and connects directly
to the configured light bar. This is independent of the old light_control app.
Serial commands include `ble_status`, `ble_light light_on`, `light_off`,
`red_light`, `green_light`, `blue_light`, `evening_light`, `music_mode`,
`brightness_high`, `brightness_mid`, `brightness_low` and `white_light`.
Onboard `on`/`off` LED commands keep their original meaning.

See [Bluetooth setup, packet format and limitations](docs/BLUETOOTH.md).
