# Bluetooth light-bar integration

This feature is independent of Desktop/light_control. Only its established wire
format and the matching saved presets were adapted. The firmware does not import
its application, audio DSP, website, recognition code or runtime settings files.

## Call flow and ownership

```
normal accepted voice -> executeCommand("recognized", label)
  -> commands/voice/recognized_voice.cpp
     -> executeCommand("voice", label) -> existing immediate OLED request
     -> executeCommand("ble_light", label) -> commands/bluetooth/ble_light.cpp
        -> bluetooth/ble_bridge -> command_delivery (one latest intent)
flow_control -> Bluetooth::update -> bounded transport mailbox
light_bar_link worker -> light_protocol plan -> SDK AES -> light-bar GATT writes
laptop -> laptop_link service -> ble_transport music snapshot -> light_bar_link worker -> rhythm
laptop -> laptop_link song v2 -> BLE mailbox -> executeCommand("song") -> OLED
light_bar_link worker -> ble_transport status packet -> laptop_link notification
```

`main.cpp`, capture, frontend, model bytes, thresholds, OLED transfer and LED
behavior are unchanged. The model's accepted-result dispatch is changed by one
line. The flow controller initializes BLE after the model and before I2S, then
polls its bounded mailbox before the second microphone drain. One BLE worker
handles radio waits; the existing recognition worker is unchanged. No radio
operation or callback logs serial text or dispatches application commands.

`ble_config.h` owns UUIDs/address/timings; `light_protocol` owns profile/packet
encoding; `command_delivery` owns settling/freshness; `ble_transport` owns the
shared NimBLE lifecycle, command mailbox and status; `laptop_link` owns the music
service; `light_bar_link` owns scanning, SDK AES and GATT writes; `ble_bridge`
exposes the main-loop API. No second audio pipeline,
PCM buffer, display buffer or inference queue was introduced.

## Delivery policy

- Keep the existing 500 ms recognition block. It filters confirmations, not BLE.
- BLE sends after 650 ms without a **different confirmed mapped label**. A newer
  different label replaces pending work and restarts the timer; an identical
  pending label refreshes its timestamp without starving delivery.
- OLED updates immediately. Reject labels never trigger BLE. Raw `test`, `voice`
  and `song` do not trigger BLE light actions. Serial light aliases use the same settling path.
- One pending intent/mailbox, no accumulated command queue. Disconnected fresh
  intent may wait up to 5 s; stale commands are never replayed after reconnect.
- Recording or manual voice test cancels pending/remaining command work. A newer
  generation invalidates old work between packets; an already sent packet cannot
  be recalled. Palette writes are not an atomic transaction.
- No persistent remote-state readback. Profile state is the last intended RAM
  state and starts off on each boot. External controllers can make it inaccurate.
  Failed or interrupted delivery is reported by status, not silently retried as
  an unbounded old command. Issue a fresh command to restore the desired scene.

650 ms is a provisional compromise, not a proven universal optimum. Replay with
current acceptance and 500 ms blocking found the crosscheck's one intermediate
label change removed by waits >=550 ms. At 650 ms, different-command delivery
recall changed from 86.01% to 85.78%; validation stayed 88.31%. At >=750 ms the
validation sequences started losing more separate commands (87.91% at 750 ms).
Synthetic corrections 520 ms apart collapse to the final label at 650 ms, while
separate commands 1 s apart survive. A correction 780 ms later still produces two
writes; intentional commands <=650 ms apart may be combined. These are logical
delivery simulations over archived predictions, not measured radio/optical timing.
Raw sweep artifacts are in sibling voice_recog/artifacts/diagnostics/
ble_bridge_20261221_213303/. Do not retune acceptance from this delivery-only sweep.

## Supported commands / reference preset snapshot

`ble_light LABEL` and these direct serial aliases target the external light:

| Label | Snapshot behavior |
| --- | --- |
| light_on / light_off | Restore intended scene and power on / power off |
| red_light | RGB FF0088, brightness 50, power on |
| green_light | RGB 009400, brightness 50, preserve power |
| blue_light | RGB 0076F5, brightness 50, power on |
| evening_light | C23DFF -> 00FFEE static seven-zone gradient, brightness 50, power on |
| music_mode | Music pattern 0, preserve power; laptop supplies levels |
| brightness_high / brightness_mid / brightness_low | 100 / 35 / 15, preserve mode/power |
| white_light | RGB FFFFFF, preserve brightness/power |

These deliberately match the saved reference profiles, including red's pinkish
RGB. Editing reference settings later does not alter firmware. Profiles selected
while off remain RAM state until light_on. Onboard serial `on`/`off` still control
only the ESP LED. `ble_status` reports enabled/light/laptop/pending state, wait,
write/failure/invalid-input counters and last error. Error enum: 0 OK, 1 heap,
2 init, 3 worker, 4 scan, 5 connect, 6 discovery, 7 write, 8 palette ACK timeout,
9 crypto API, 10 cancelled. GATT/ACK success is not optical confirmation.

## Connections and packets

The ESP is both a central for target `43:D7:7D:38:D0:39` and a peripheral named
`VoiceCmd-ESP32`. Close the old laptop light controller normally before having
ESP connect to that same light; do not force another program's connection closed.
Passive scans preserve the observed address type. Retry interval is 5 s with
bounded scan/connect/ACK waits. No Wi-Fi or Bluetooth Classic is required.
NimBLE-Arduino 2.6.1 is pinned; AES uses the supported ESP SDK, with the existing
protocol key. No pairing/bonding/authentication was added to the laptop service;
nearby clients can supply music levels. Do not treat it as an authenticated link.

| ESP service/characteristic | UUID suffix (prefix 67181a3d-4c0e-4fb0-83c0-2aef1b40) | Access |
| --- | --- | --- |
| Music service | 4000 | Advertised |
| Music input | 4001 | Write / write without response, exactly 3 bytes |
| Status | 4002 | Read / notify, 8 bytes |
| Song information v2 | 4003 | Write with response, up to 20 bytes |

Music packet: `[version=1, pattern=0..5, level=0..100]`. Invalid size/version/range
is rejected and counted. Only the latest input is retained, forwarding at most
once per 20 ms when intended power is on in music mode. Inputs >500 ms old or a
laptop disconnect produce one neutral wire level (the light protocol uses 1 for
zero); no stale backlog or synthetic beat. Gain/EQ must be applied by the sender.

Song v2 packet: `[version=2, field, sequence, total, offset, UTF-8 bytes]`.
Field 1 is title (up to 255 bytes), field 2 is artist (up to 255), and field 3
clears the displayed song. The five-byte header leaves at most 15 text bytes
per write. Both fields must finish with the same sequence before the main loop
calls the `song` display command. A track change sends a new sequence. The
existing three-byte version-1 level characteristic stays compatible.
Field 4 carries one progress byte, 0..100 percent or FF when the Windows media
timeline is unavailable. The ESP accepts it only for the completed song with the
matching sequence. The song animation updates the bottom OLED page without hiding the screen;
a newer voice or dark command keeps control of the display. The title uses 10x13-pixel cells and the artist uses 7x10-pixel cells. Both stay on one
line and scroll horizontally when wider than the OLED. `NOW PLAYING` sits at the top right. Progress
uses a 20-character ASCII-style bar such as `[#########---------]`. The 255-byte
per-field protocol bound covers unusually long names; longer names end in `...`
at a complete UTF-8 character boundary.

Status bytes: version, flags (initialized=1, light=2, laptop=4, music=8,
intended-power=16), last error, last music level, last completed label enum
(0..10 in the table's label order; FF means none), write counter low/high,
transport-mailbox pending flag. Flags/profile are intended state, not optical
readback. Status notifies at most every 250 ms.

Light control uses the existing control/feedback/palette/rhythm characteristic
UUIDs from ble_config. Control/rhythm packets are standard AES-128 ECB blocks;
palette chunks use the reference's unencrypted 20-byte format. Control/palette
prefer acknowledged GATT writes. Rhythm prefers write without response. Static
gradient requires feedback notifications and MULTOK/MULTREOK/MULTCPOK replies;
never substitute native moving effect 7. Unavailable gradient support fails that
request rather than reporting success.

## Independent laptop sender

The optional helper requires Python plus `pip install -r laptop_ble/requirements_ble.txt`.
It does not run the old application or add it as a dependency.

```powershell
python laptop_ble/ble_music.py --status
python laptop_ble/ble_music.py --level 35 --duration 10
python laptop_ble/ble_music.py --wav C:\audio\song.wav
# Another local producer can stream integer levels or {"mode":0,"level":50} lines:
producer | python laptop_ble/ble_music.py --stdin
```

Use `light_on`, then `music_mode` to enable external light music. Service discovery
finds the ESP; optional `--address` is the ESP peripheral address, not the light
MAC. WAV mode follows a PCM16 mono/stereo file's RMS envelope without playing it;
it skips outdated samples after stalls. Constant-level mode and stdin provide
transport entry points, not the old app's separator/EQ/live system-audio capture.
Default WAV gain is 2.5, applied on the laptop only. Senders should update at a
steady 20 ms cadence. Input end/disconnect sends neutral best-effort.

### Spotify desktop sender (Windows)

```powershell
python -m pip install -r laptop_ble/requirements_spotify.txt
python laptop_ble/spotify_music.py
# If discovery fails, pass the ESP address with --address.
```

The sender reads the currently playing Spotify session through Windows media
controls and sends title/artist only when they change. A timeline percentage
is sent when it changes, normally at most once per second and immediately
on a track change. It captures the default
speaker's loopback signal, reduces each 20 ms audio block to an RMS level and
sends it through the existing version-1 music characteristic. When Spotify
is paused or absent, the sender sends zero. Other applications on that speaker
contribute while Spotify is playing; this is not Spotify process isolation
or the Windows volume-slider setting. `--speaker` selects another output, and
`--gain` adjusts the level. `music_mode` is still required for the external
light bar to react. The song title display is independent of light mode.

Use `song Title|Artist` and then `songprogress 50` over serial to test the
OLED without Spotify. `song` with no argument clears it. English names use the
existing scaled Adafruit glyphs. Non-ASCII names use the separate U8g2 Chinese
font adapter in `src/output/chinese/`. The laptop uses OpenCC locally to simplify
both display fields before UTF-8 truncation and BLE packet creation. The sender
logs the original text as `Song:` and adds `OLED:` when conversion changes it.
The display copy also substitutes the common second-person pronoun for the
feminine variant missing in GB2312. Unsupported glyphs still display as ?.
Serial song commands bypass the laptop converter.

To start it automatically after signing in to Windows, run:

```powershell
.\laptop_ble\install_spotify_startup.ps1
```

For a manual background start, double-click `laptop_ble\start_background.bat`.
Both the batch file and the sign-in shortcut run `start_hidden.vbs`, which starts
`run_spotify_music.ps1`. The watchdog keeps a single instance per Windows session.
Use `-ShortcutOnly` with the installer to repair the shortcut without reinstalling
packages. Watchdog logs are in `%LOCALAPPDATA%\VoiceCmdMachine\spotify_watchdog.log`.

The installer creates a dedicated `.venv-spotify` environment and a shortcut in
your personal Startup folder. The hidden sender retries BLE connections and logs
to `%LOCALAPPDATA%\VoiceCmdMachine\spotify_music.log`. To disable future
startup, run `.\laptop_ble\install_spotify_startup.ps1 -Remove`. It starts after
you sign in, when Windows makes desktop audio and BLE available.

## Validation and limits

The experiment branch holds temporary vector-generation and waiting-time sweep
tools. Permanent host regression tests remain separate from firmware:
`scripts/test_ble.ps1 -Compiler <g++> -Python <python> -OutputDirectory <diagnostics>`.
They exercise delivery/routing/cancellation/expiry, all 11 commands from three
starting states against 33 reference cases/38 packets, and sender validation.
Existing native recording/flow/OLED/acceptance/log tests are retained.

## December 22 board check

The original 96 KiB tensor arena left too little internal RAM for BLE startup.
The controller reported an allocation failure and reset the board before the
first OLED update. The firmware now limits the runtime arena to 24 KiB and
checks internal free RAM and the largest free block before starting BLE.

On the ESP32-C3 the selected model used 18,756 arena bytes. BLE initialized,
voice predictions continued, and the OLED acknowledged repeated frames. The
user confirmed that Hello World was upright. Neither BLE peer was connected.
Simultaneous connections, light-bar actions and radio performance remain
unverified. With BLE initialized, the largest free block observed was under
12 KiB. This prevented the old recorder from allocating 32,000 bytes.
Recognition now frees its 32,640-byte window before recording. On December 22,
with BLE enabled and no peers connected, the largest free block measured
32,756 bytes between freeing the clip and restoring recognition on cancellation.
Check this again with connected peers before assuming the same headroom.
