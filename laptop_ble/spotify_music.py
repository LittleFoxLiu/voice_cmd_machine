"""Send Spotify desktop title/artist and live speaker level to VoiceCmd-ESP32.

Windows only. Level comes from the default speaker loopback, so other apps using
that speaker also contribute; keep other audio quiet for a Spotify-only signal.
"""
import argparse
import asyncio
from datetime import datetime, timezone
import math
import json
import os
from pathlib import Path
import sys
import threading
import time

from ble_music import INFO_UUID, INPUT_UUID, INTERVAL, SERVICE_UUID, encode, progress_frame, song_frames

SAMPLE_RATE = 48000
FRAME_SAMPLES = 960
MUSIC_STALE_SECONDS = 0.5
PROGRESS_INTERVAL_SECONDS = 1.0
OPERATION_TIMEOUT_SECONDS = 20.0
CAPTURE_TIMEOUT_SECONDS = 15.0


class Heartbeat:
    """Report actual sender progress, never from an independent timer thread."""
    def __init__(self, path=None):
        self.path = Path(path) if path else None
        self.last_write = None
        self.sequence = 0

    def pulse(self, state, force=False):
        if self.path is None:
            return
        now = time.monotonic()
        if not force and self.last_write is not None and now - self.last_write < 2.0:
            return
        self.sequence += 1
        temporary = self.path.with_suffix('.tmp')
        temporary.write_text(json.dumps({
            'pid': os.getpid(), 'sequence': self.sequence, 'state': state,
            'utc': datetime.now(timezone.utc).isoformat(),
        }), encoding='utf-8')
        os.replace(temporary, self.path)
        self.last_write = now


async def bounded(awaitable):
    return await asyncio.wait_for(awaitable, timeout=OPERATION_TIMEOUT_SECONDS)


class LoopbackLevels:
    def __init__(self, gain, speaker_name=None):
        self.gain = gain
        self.speaker_name = speaker_name
        self.lock = threading.Lock()
        self.stop = threading.Event()
        self.value = 0
        self.updated = 0.0
        self.error = None
        self.started_at = time.monotonic()
        self.thread = threading.Thread(target=self._capture, daemon=True)

    def start(self):
        self.thread.start()

    def _capture(self):
        try:
            import numpy as np
            import soundcard as sc
            speaker = sc.get_speaker(self.speaker_name) if self.speaker_name else sc.default_speaker()
            if speaker is None:
                raise RuntimeError('No speaker output was found')
            loopback = sc.get_microphone(id=str(speaker.id), include_loopback=True)
            if loopback is None:
                raise RuntimeError('The selected speaker has no WASAPI loopback source')
            with loopback.recorder(samplerate=SAMPLE_RATE) as recorder:
                while not self.stop.is_set():
                    audio = recorder.record(numframes=FRAME_SAMPLES)
                    samples = np.asarray(audio, dtype=np.float64)
                    rms = math.sqrt(float(np.mean(samples * samples))) if samples.size else 0.0
                    level = max(0, min(100, round(rms * self.gain * 100)))
                    with self.lock:
                        self.value, self.updated = level, time.monotonic()
        except Exception as exc:
            with self.lock:
                self.error = str(exc)

    def check_health(self):
        with self.lock:
            if self.error:
                raise RuntimeError(f'Laptop speaker loopback failed: {self.error}')
            if time.monotonic() - (self.updated or self.started_at) > CAPTURE_TIMEOUT_SECONDS:
                raise RuntimeError('Laptop speaker loopback stopped producing samples')

    def snapshot(self):
        with self.lock:
            if self.error:
                raise RuntimeError(f'Laptop speaker loopback failed: {self.error}')
            if time.monotonic() - self.updated > MUSIC_STALE_SECONDS:
                return 0
            return self.value


def timeline_progress(timeline, now=None):
    """Return a bounded percentage, or None if Windows has no usable duration."""
    if timeline is None:
        return None
    try:
        start = timeline.start_time.total_seconds()
        end = timeline.end_time.total_seconds()
        position = timeline.position.total_seconds()
        updated = timeline.last_updated_time
        if not all(math.isfinite(value) for value in (start, end, position)) or end <= start:
            return None
        if updated is not None:
            if updated.tzinfo is None:
                updated = updated.replace(tzinfo=timezone.utc)
            elapsed = ((now or datetime.now(timezone.utc)) - updated).total_seconds()
            if math.isfinite(elapsed):
                position += max(0.0, elapsed)
        return max(0, min(100, round(100 * (position - start) / (end - start))))
    except (AttributeError, OverflowError, TypeError, ValueError):
        return None


async def spotify_track(manager, playing_status):
    for session in manager.get_sessions() or ():
        if 'spotify' not in str(session.source_app_user_model_id).lower():
            continue
        playback = session.get_playback_info()
        if playback is None or playback.playback_status != playing_status:
            continue
        properties = await session.try_get_media_properties_async()
        if properties and properties.title:
            try:
                timeline = session.get_timeline_properties()
            except OSError:
                timeline = None
            return (str(properties.title), str(properties.artist or ''),
                    timeline_progress(timeline))
    return None


async def connect_device(address, scanner):
    if address:
        return address
    device = await scanner.find_device_by_filter(
        lambda _, advertisement: SERVICE_UUID.lower() in
        [value.lower() for value in advertisement.service_uuids], timeout=10)
    if device is None:
        raise RuntimeError('VoiceCmd-ESP32 was not found')
    return device


async def send(args):
    heartbeat = Heartbeat(getattr(args, 'heartbeat_file', None))
    heartbeat.pulse('starting', force=True)
    try:
        from bleak import BleakClient, BleakScanner
        from song_text import SongText
        from winrt.windows.media.control import (
            GlobalSystemMediaTransportControlsSessionManager as SessionManager,
            GlobalSystemMediaTransportControlsSessionPlaybackStatus as PlaybackStatus,
        )
    except ImportError as exc:
        raise RuntimeError('Install dependencies with: python -m pip install -r laptop_ble/requirements_spotify.txt') from exc

    song_text = SongText()
    manager = None
    levels = LoopbackLevels(args.gain, args.speaker)
    levels.start()
    try:
        while True:
            try:
                levels.check_health()
                heartbeat.pulse('connecting', force=True)
                if manager is None:
                    manager = await bounded(SessionManager.request_async())
                device = await bounded(connect_device(args.address, BleakScanner))
                heartbeat.pulse('device-found', force=True)
                async with BleakClient(device, timeout=OPERATION_TIMEOUT_SECONDS) as client:
                    level_char = client.services.get_characteristic(INPUT_UUID)
                    info_char = client.services.get_characteristic(INFO_UUID)
                    if level_char is None or info_char is None:
                        raise RuntimeError('ESP firmware does not expose both music characteristics; install the v2 firmware')
                    level_response = 'write-without-response' not in level_char.properties
                    if level_response and 'write' not in level_char.properties:
                        raise RuntimeError('Music level characteristic is not writable')
                    if 'write' not in info_char.properties:
                        raise RuntimeError('Song information characteristic requires write-with-response')
                    print('Connected to VoiceCmd-ESP32. Press Ctrl+C to stop.', flush=True)
                    previous_track = object()
                    previous_progress = object()
                    last_progress_sent = 0.0
                    sequence = 0
                    current = None
                    next_metadata = 0.0
                    while client.is_connected:
                        started = time.monotonic()
                        levels.check_health()
                        if started >= next_metadata:
                            try:
                                current = await bounded(spotify_track(manager, PlaybackStatus.PLAYING))
                            except Exception as exc:
                                raise RuntimeError(f'Spotify metadata read failed: {exc}') from exc
                            next_metadata = time.monotonic() + args.metadata_interval
                        level = levels.snapshot() if current else 0
                        await bounded(client.write_gatt_char(level_char, encode(args.mode, level), response=level_response))
                        heartbeat.pulse('streaming' if current else 'idle')
                        track = current[:2] if current else None
                        track_changed = track != previous_track
                        if track_changed:
                            sequence = (sequence + 1) & 0xFF
                            title, artist = track if track else ('', '')
                            display_title, display_artist = song_text.for_display(title, artist)
                            for frame in song_frames(display_title, display_artist, sequence):
                                await bounded(client.write_gatt_char(info_char, frame, response=True))
                                heartbeat.pulse('metadata')
                            print(f'Song: {title} - {artist}' if track else 'Song: stopped', flush=True)
                            if (display_title, display_artist) != (title, artist):
                                print(f'OLED: {display_title} - {display_artist}', flush=True)
                            previous_track = track
                            previous_progress = object()
                        if current and current[2] != previous_progress and (
                                track_changed or started - last_progress_sent >= PROGRESS_INTERVAL_SECONDS):
                            await bounded(client.write_gatt_char(
                                info_char, progress_frame(current[2], sequence), response=True))
                            previous_progress = current[2]
                            last_progress_sent = time.monotonic()
                        await asyncio.sleep(max(0, INTERVAL - (time.monotonic() - started)))
            except Exception as exc:
                levels.check_health()
                manager = None  # Reacquire Windows media sessions after failures/resume.
                print(f'Spotify sender retry: {type(exc).__name__}: {exc}', file=sys.stderr, flush=True)
            heartbeat.pulse('retrying', force=True)
            await asyncio.sleep(2.0)
    finally:
        levels.stop.set()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--address', help='ESP32 BLE address; omit to scan by service UUID')
    parser.add_argument('--speaker', help='Optional Windows speaker name or ID; defaults to the system speaker')
    parser.add_argument('--mode', type=int, default=0, help='Light-bar rhythm mode 0..5')
    parser.add_argument('--gain', type=float, default=2.5, help='Loopback RMS gain before scaling to 0..100')
    parser.add_argument('--metadata-interval', type=float, default=1.0, help='Spotify metadata poll seconds')
    parser.add_argument('--heartbeat-file', help=argparse.SUPPRESS)
    args = parser.parse_args()
    encode(args.mode, 0)
    if not math.isfinite(args.gain) or args.gain <= 0 or not math.isfinite(args.metadata_interval) or args.metadata_interval <= 0:
        parser.error('gain and metadata-interval must be positive finite values')
    try:
        asyncio.run(send(args))
    except KeyboardInterrupt:
        pass
    except RuntimeError as exc:
        parser.exit(2, f'ERROR: {exc}\n')


if __name__ == '__main__':
    main()
