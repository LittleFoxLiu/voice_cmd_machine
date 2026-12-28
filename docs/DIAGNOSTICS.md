# Centralized firmware diagnostics

The working branch is `feature/centralized-diagnostics`, based on the clean local
`experiment/wake-command` at `1825e76`. This change is local. No merge, remote
push, model replacement, build or board upload was performed.

## Serial commands

Send one command per line. The command registry selects the dedicated
`CommandTarget::Diagnostics`. These one-shot handlers never replace a pending
display, recording, trace or voice test callback.

| Command | Response |
| --- | --- |
| `errorstatus` | Total events, suppressed repeats, diagnostic drops, pending events and the separate serial message drop counter since boot |
| `errorlast` | Most recently submitted event, including a suppressed or dropped one, or an empty-history message |
| `errorclear` | Clear diagnostic counters, rate limits, last event and pending diagnostic events. Existing serial entries, logger counters, ongoing condition flags and device state stay intact |
| `systemstatus` | Microphone running and last sample gap, voice state and job age, pending OLED work and age, BLE initialization and connections, recording activity and current free heap |

Example of one formatted event, for illustration only

```text
[ERROR][12540 ms][OLED][E2002] I2C transfer failed drv=2 queued/expected=16/16 n=3 monitor.cpp:sendDisplayPacket:42
```

The actual code for a short payload is E2009. E2002 means the whole payload was
queued but the bus returned an error. Queued bytes do not prove delivery. The
driver field defaults to zero where an API supplies no numerical error. The
I²S driver uses ESP_FAIL for both overflow and incomplete frames. E1002 and
E1003 distinguish them. The timestamp is milliseconds since boot at detection.
The count is cumulative for that application code at event submission.

## Ownership and call flow

| File under the project root | Role |
| --- | --- |
| `include/diagnostics/diagnostics_config.h` | Queue depth, repeat interval, advisory thresholds and source-location switch |
| `include/diagnostics/error_catalog.def` | Single list of stable serial numbers, severities, text and numerical field names |
| `include/diagnostics/error_codes.h` | Scoped severity and error enums. Enum indexes are dense and private to the build. Use the E numbers in log readers |
| `include/diagnostics/error_manager.h` | Fixed event and statistics types, reporting macro and task or foreground entry points |
| `src/diagnostics/error_manager.cpp` | Owns counters, latest event, bounded FIFO, suppression, history and handoff to the serial queue |
| `include/diagnostics/error_messages.h`, `src/diagnostics/error_messages.cpp` | Convert an event to one line with the immutable catalog, without touching serial or device state |
| `include/diagnostics/system_monitor.h`, `src/diagnostics/system_monitor.cpp` | Time checks, condition edges and a read-only status command |
| `src/commands/diagnostics/diagnostics.cpp` | Four command registrations that call the manager or monitor |
| `test/native_recording/diagnostics_test.cpp` | Isolated regression source with mock time and devices, real manager, registry, monitor and text queue |
| `docs/DIAGNOSTICS.md` | This guide and change report |

### Reporting

1. A task detects a fault and calls `REPORT_ERROR(code, driver, value, reference)`.
   Only the code is required. The macro captures static source identifiers.
   ISR overflow handling still only sets a flag. The next audio read reports it
   in `discardOverflow()`. Laptop callbacks still update their existing mailboxes
   and counters. The radio worker reports transport failures after releasing its
   status lock. The inference worker reports extraction and invocation failures.
2. `Diagnostics::reportError()` copies numeric fields and static source pointers.
   Inside one short ESP32 critical section it updates the code count and latest
   event, then counts a repeat or drop, or appends to the eight-entry FIFO.
   Severity follows the immutable code definition. Events need no string copies,
   task creation, heap allocation, formatting or serial I/O.
3. `updateFlowControl()` calls `Diagnostics::processErrors()` only outside
   recording and partial packets. At most one event leaves the FIFO per pass.
   Automatic transfers wait during trace focus and while the serial queue has
   fewer than two free entries. One serial slot remains available to other producers.
4. After unlocking, `submit()` calls `formatError()` and then
   `queueSerialText(..., SerialTextKind::Diagnostic)`. A failed handoff increments
   the drop count without generating another event. Explicit status commands use
   the same text queue and can be requested during trace focus.
5. The existing `updateLog()` checks USB capacity, retries short writes and sends
   the bytes. PlatformIO's existing `log2file` monitor filter writes received
   text to `logs/device-monitor-<date-time>.log` while the monitor is open.

The FIFO retains older pending events when full. The separate latest-event copy
still advances. Automatic reports are limited to one per code per 2 seconds,
even when driver details vary. A first event dropped because of a full FIFO
does not start a suppression interval. These are counts of reports. A single
fault can cause more than one report, for example an acknowledgement timeout
followed by the existing BLE delivery failure, or an audio gap and a failed clip.
The latest event may therefore describe a consequence. Read preceding lines
for the initiating fault. The manager does not change the BLE status counters.

### Monitoring

`setup() → initializeFlowControl() → Diagnostics::initializeMonitor()` starts
timing after blocking setup. Static error storage is available during setup.

```text
loop() → updateFlowControl()
  handleMicrophoneControl()
  handleSerialInput()                      outside a partial packet
  voice_model_poll()                       outside recording
  updateCommands()                         outside a partial packet
  Bluetooth::update()                      existing delivery gate
  handleMicrophoneControl()
  updateDisplayControl()                   outside a partial packet
  Diagnostics::updateMonitor()
  Diagnostics::processErrors(), updateLog() outside recording and partial packets
  recording_poll(), delay(1)
```

The monitor checks the loop interval on each pass. Every 100 ms it samples
microphone activity, the voice worker, BLE and the current OLED request.
Heap inspection runs once per second. There is no catch-up loop. Persistent
conditions report on entry and rearm after an observed recovery. Unsigned
32-bit subtraction handles millisecond wraparound. The new thresholds are
starting points for diagnosis, not measured hardware limits.

| Check | Source and reasoning |
| --- | --- |
| Loop interval ≥150 ms | A long gap across several normal audio blocks deserves investigation. Only visible after the loop resumes |
| Sample gap ≥500 ms | `audio_capture_is_running()` and `microphoneLastSamplesAt()`. Silence still produces samples, including warm-up, test and recording drains |
| Job waiting ≥500 ms or processing ≥750 ms | `voice_model_status()` snapshots the job and worker timestamps with `resultLock`. A queued job includes snapshot preparation. Processing includes extraction, quantization, inference and result preparation. Ignore idle, unavailable, paused, test and recording modes |
| Prediction age ≥1,000 ms | A full audio window has elapsed. `voice_model_poll()` checks age after epoch validation because the mailbox is transient. This issues a warning only. The existing rejection setting stays zero |
| OLED request ≥1,500 ms | `displayUpdatePending()` and `displayRequestedAt()` measure a single accepted request. Replacements restart the clock. A grace interval avoids classifying recording pauses as device stalls |
| BLE | `transportStatus()` supplies the invalid-frame delta. `transportMusicSample()` copies the latest level and time under the laptop lock. Only connected, valid nonzero levels older than the existing 500 ms freshness limit trigger a stale warning outside recording and tests |
| BLE connect and acknowledgement | Use actual NimBLE connection failures and the existing reply timeout at their source. E4012 requires BLE_HS_ETIMEOUT. No periodic assumption that a device must connect. Scanning without finding a light is normal |
| Recording | `recording_poll()` reports the existing 3 s capture and 5 s no-write-progress deadlines before the original error or cleanup transition. Manual test timeouts remain with the test command |
| Heap <8,192 bytes | A small remaining internal heap warrants inspection. Total free bytes cannot prove a contiguous allocation will succeed. Allocation failures are also recorded directly |

### Serial migration and compatibility

- Runtime messages moved from the microphone controller to the capture driver,
  including distinct DMA, driver read and frame-alignment outcomes. OLED bus
  errors, retry exhaustion and refused display commands now submit events.
- Voice ring restoration and feature or inference errors, manual test refusals
  and failures, rejected light commands, invalid serial lines, unknown or
  duplicate commands, recording syntax and busy responses use the manager.
  The usage text remains in the catalog. These human-readable responses now
  have diagnostic prefixes and can be delayed or rate limited.
- Direct prints remain for I²S, display, model and BLE startup failures so
  bootstrap failures are visible before normal servicing. Critical I²S
  cleanup and shutdown failures retain reset instructions. Startup reports
  may therefore appear as both direct text and a structured event.
- All three `LOG_ERROR` responses remain direct because they are trace protocol
  replies and the queue may be full. `vlog`, `vstop`, `vstat`, `ble_status`,
  voice metadata, sequence rows, existing packet guards and the binary
  recorder's error payloads retain their original paths. PCM and CRC bytes
  never enter either text or diagnostic queues.
- No automatic recovery, watchdog, new delivery rule, recognition threshold,
  retry, display policy or command acceptance rule was added.

## Resource estimate and limitations

On a 32-bit ESP32-C3, the 61 code counters are approximately 488 bytes.
Eight 36-byte events consume about 288 bytes, plus about 52 bytes for the
statistics including the last event. Allow roughly **1 KiB of additional static
RAM** in total for those objects, lock, timestamps, four handlers and other
state. The formatter uses a 225-byte line and 48-byte detail buffer on the
main stack, plus locals and library stack usage. The catalog contains about
1.45 kB of description strings and about 732 bytes of table entries before
deduplication, plus field labels, formats, source strings and executable code.
These are layout estimates, not linked sizes. The existing serial FIFO is reused.

Set `-DDIAGNOSTICS_SOURCE=0` consistently for the entire build to omit source
strings and save about 108 bytes across eight queued events and the last event.
By default the display limits filenames to 24 characters and functions to 26.
The source identifies the reporting site, which can be a shared failure helper.

An eligible idle pass checks time and queue state. Successful reads update a
timestamp. Each worker start records its timestamp under the existing result
lock. Normal error submission takes constant work. Clearing explicitly zeros
61 counters. No runtime or latency measurement was performed.

A frozen loop cannot report in real time. Periodic checks may miss short
episodes, constantly replaced display requests or a worker that never receives
a job. The worker check cannot identify which instruction stalled. DMA flags
can coalesce multiple interrupts. Invalid laptop frames are counted in batches.
One old nonzero level cannot establish why a sender stopped. BLE links have
individually consistent snapshots, not one atomic cross-device instant. A
disconnected or overloaded serial consumer may miss events. Long tracing or
recording sessions can fill the diagnostic FIFO. State is volatile across reboot.

## Error catalog

| Code | Severity | Enum member | Meaning | Detail pair |
| --- | --- | --- | --- | --- |
| E1001 | Error | `MicrophoneInit` | I2S setup failed | — |
| E1002 | Error | `MicrophoneOverflow` | DMA overflow, audio gap | — |
| E1003 | Error | `MicrophoneAlignment` | Partial I2S frame | bytes/frame |
| E1004 | Error | `MicrophoneRead` | I2S read failed | — |
| E1005 | Warning | `MicrophoneStall` | No microphone samples | ms/limit |
| E1006 | Critical | `MicrophoneShutdown` | I2S cleanup failed, reset needed | — |
| E2001 | Error | `DisplayBusInit` | I2C setup failed | — |
| E2002 | Error | `DisplayTransfer` | I2C transfer failed | queued/expected |
| E2003 | Error | `DisplayControlByte` | I2C control byte missing | queued/expected |
| E2004 | Error | `DisplayInit` | SH1106 setup failed | — |
| E2005 | Error | `DisplayRetries` | Display update failed after retries | tries/limit |
| E2006 | Warning | `DisplaySlow` | OLED request still pending | ms/limit |
| E2007 | Warning | `DisplayUnavailable` | Display unavailable | — |
| E2008 | Warning | `DisplayRequest` | Display request refused | — |
| E2009 | Error | `DisplayShortWrite` | I2C short payload write | queued/expected |
| E3001 | Error | `ModelInit` | Voice model setup failed | — |
| E3002 | Error | `Snapshot` | Audio snapshot failed | — |
| E3003 | Error | `Features` | Feature extraction failed | — |
| E3004 | Error | `Inference` | TFLM invocation failed | — |
| E3005 | Warning | `InferenceSlow` | Voice processing slow | ms/limit |
| E3006 | Warning | `WorkerWaiting` | Worker has not started | ms/limit |
| E3007 | Warning | `PredictionOld` | Late live prediction | ms/limit |
| E3008 | Warning | `TestModel` | Test model unavailable | — |
| E3009 | Error | `TestCapture` | Test clip lost | — |
| E3010 | Error | `TestTimeout` | Test capture timed out | — |
| E3011 | Error | `TestInference` | Test result unavailable | — |
| E3012 | Error | `TestInferenceTimeout` | Test inference timed out | — |
| E4001 | Error | `BleInit` | BLE setup failed | — |
| E4002 | Warning | `BleScan` | BLE scan failed | — |
| E4003 | Warning | `BleConnect` | Light connection failed | — |
| E4004 | Error | `BleDiscovery` | Service discovery failed | — |
| E4005 | Error | `BleWrite` | Light delivery failed | — |
| E4006 | Warning | `BleAck` | Light reply timed out | ms/limit |
| E4007 | Error | `BleCrypto` | BLE codec failed | — |
| E4008 | Info | `BleCancelled` | Light job cancelled | — |
| E4009 | Warning | `BleMusicInvalid` | Invalid laptop frames | new/total |
| E4010 | Warning | `BleMusicOld` | Music level outdated | ms/limit |
| E4011 | Warning | `BleRejected` | Unsupported or paused light request | — |
| E4012 | Warning | `BleConnectTimeout` | Light connect timed out | — |
| E4013 | Error | `BleRemoteError` | Light returned ERROR | — |
| E5001 | Error | `RecordingMetadata` | Recording header too large | — |
| E5002 | Warning | `RecordingLabel` | Invalid recording label | — |
| E5003 | Warning | `CaptureUnavailable` | Microphone unavailable or warming up | — |
| E5004 | Error | `RecordingTimeout` | Recording timed out | samples/target |
| E5005 | Error | `RecordingTransfer` | Recording USB stalled | sent/packet |
| E5006 | Error | `RecordingAudio` | Recording clip lost | — |
| E5007 | Warning | `RecordingBusy` | Recording busy, use stoprecord | — |
| E5008 | Warning | `SerialLine` | Input line too long. Ignored. | — |
| E6001 | Warning | `LowHeap` | Low internal heap | free/limit |
| E6002 | Error | `RingAllocation` | Audio window allocation failed | bytes/free |
| E6003 | Error | `ClipAllocation` | Recording allocation failed | samples/width |
| E6004 | Error | `BleHeap` | Insufficient BLE memory | — |
| E6005 | Error | `BleWorker` | BLE worker unavailable | — |
| E6006 | Warning | `LoopDelay` | Long loop interval | ms/limit |
| E6007 | Error | `ModelAllocation` | Voice buffers unavailable | — |
| E6008 | Error | `ModelWorker` | Voice worker unavailable | — |
| E7001 | Warning | `UnknownCommand` | Unknown command. | — |
| E7002 | Error | `DuplicateCommand` | Duplicate command name. | — |
| E7003 | Warning | `TestBusy` | Voice test already running | — |
| E7004 | Info | `TestInterrupted` | Recording took over test | — |
| E7005 | Warning | `RecordArguments` | Usage: record &lt;label&gt; [positive_sample_number] | — |

## Validation scope

Source review covered scheduling, task ownership, lock boundaries, time arithmetic,
the text queue and recorder guards. Static checks covered unique error numbers,
matching production references, local includes, command literals, line lengths,
modified file whitespace, test-runner syntax and selected baseline comparisons
for recording packets, trace format, recognition age rejection, GATT writes and
display retries. The conservative diagnostic line bound is 204 bytes including
the newline. The existing serial entry limit is 224 bytes.

The isolated regression sources cover both source-location builds, queue
pressure, rollover, suppressed and dropped events, command dispatch, monitoring
guards, capture distinctions, display errors, recording deadlines and scheduler
order. The host lock mock only checks balanced single-thread use. No native
compilation, test execution, firmware build, upload or hardware verification
was performed. Live timing, memory headroom and real task contention remain
unverified.

## File manifest

Paths are relative to the firmware repository.

### Created

```text
docs/DIAGNOSTICS.md
include/diagnostics/diagnostics_config.h
include/diagnostics/error_catalog.def
include/diagnostics/error_codes.h
include/diagnostics/error_manager.h
include/diagnostics/error_messages.h
include/diagnostics/system_monitor.h
src/commands/diagnostics/diagnostics.cpp
src/diagnostics/error_manager.cpp
src/diagnostics/error_messages.cpp
src/diagnostics/system_monitor.cpp
test/native_recording/diagnostics_test.cpp
```

### Modified

```text
README.md
include/bluetooth/ble_transport.h
include/control/command_handler.h
include/control/microphone_control.h
include/output/display_control.h
include/voice/voice_model.h
scripts/test_ble.ps1
scripts/test_recording.ps1
src/bluetooth/ble_internal.h
src/bluetooth/ble_transport.cpp
src/bluetooth/light_bar_link.cpp
src/commands/bluetooth/ble_light.cpp
src/commands/display/display_full.cpp
src/commands/display/display_image.cpp
src/commands/display/display_off.cpp
src/commands/display/display_song.cpp
src/commands/display/display_voice.cpp
src/commands/recording/record_start.cpp
src/commands/voice/voice_test.cpp
src/control/commands.cpp
src/control/flow_control.cpp
src/control/microphone_control.cpp
src/input/audio_capture.cpp
src/input/serial_input.cpp
src/output/display_control.cpp
src/output/monitor.cpp
src/voice/recording.cpp
src/voice/voice_model.cpp
test/native_recording/Arduino.h
test/native_recording/capture_test.cpp
test/native_recording/flow_control_test.cpp
test/native_recording/monitor_transport_test.cpp
test/native_recording/recording_test.cpp
test/native_recording/serial_text_stub.cpp
test/native_recording/voice_display_test.cpp
test/native_recording/voice_log_command_test.cpp
```
