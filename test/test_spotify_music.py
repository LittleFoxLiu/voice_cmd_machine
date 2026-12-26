import asyncio
import importlib.util
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace
import sys
import unittest
from unittest.mock import patch

sender_dir = Path(__file__).resolve().parents[1] / 'laptop_ble'
sys.path.insert(0, str(sender_dir))
spec = importlib.util.spec_from_file_location('spotify_music', sender_dir / 'spotify_music.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
from ble_music import song_frames
import song_special_cases
from song_text import SongText

class SongTextTests(unittest.TestCase):
    def test_logged_traditional_title_is_simplified_before_ble(self):
        title, artist = SongText().for_display('少一點天份', 'Shi Shi')
        self.assertEqual((title, artist), ('少一点天份', 'Shi Shi'))
        frames = song_frames(title, artist, 1)
        title_bytes = b''.join(frame[5:] for frame in frames if frame[1] == 1)
        self.assertEqual(title_bytes.decode('utf-8'), title)

    def test_display_fallback_and_artist_conversion(self):
        display = SongText().for_display('妳和吉他', 'icyball 冰球樂團')
        self.assertEqual(display, ('你和吉他', 'icyball 冰球乐团'))
        for field in display:
            field.encode('gb2312')

    def test_only_matching_display_fields_use_replacements(self):
        converter = SongText()
        with patch.object(song_special_cases, 'apply_replacements',
                          wraps=song_special_cases.apply_replacements) as handler:
            self.assertEqual(converter.for_display('愛你', '陳忻玥'), ('爱你', '陈忻玥'))
            handler.assert_not_called()
            self.assertEqual(converter.for_display('愛妳妳', '樂團'), ('爱你你', '乐团'))
            handler.assert_called_once_with('爱妳妳')
            handler.reset_mock()
            self.assertEqual(converter.for_display('Song', '妳好'), ('Song', '你好'))
            handler.assert_called_once_with('妳好')

    def test_display_variants_survive_bluetooth_encoding(self):
        converter = SongText()
        for original, expected in (
                ('祇想一生跟你走', '只想一生跟你走'),
                ('屋簷下的牠們', '屋檐下的它们'),
                ('二〇二六—麻痺⋯', '二零二六-麻痹...'),
                ('祇願妳祇愛牠', '只愿你只爱它'),
                ('虛搆的結搆', '虚构的结构')):
            with self.subTest(original=original):
                fields = converter.for_display(original, original)
                frames = song_frames(*fields, sequence=1)
                for kind in (1, 2):
                    data = b''.join(frame[5:] for frame in frames if frame[1] == kind)
                    self.assertEqual(data.decode('utf-8'), expected)

    def test_ambiguous_characters_and_names_keep_their_meaning(self):
        converter = SongText()
        with patch.object(song_special_cases, 'apply_replacements') as handler:
            self.assertEqual(converter.for_display('神祇有光', '陳忻玥'), ('神祇有光', '陈忻玥'))
            self.assertEqual(converter.for_display('搆不著', '祂〇'), ('搆不著', '祂〇'))
            handler.assert_not_called()
        self.assertEqual(converter.for_display('神祇是祇有妳', '葉蒨文'),
                         ('神祇是只有你', '叶蒨文'))

    def test_mixed_artist_and_english(self):
        title, artist = SongText().for_display('做我的初戀 (純愛不插電)', 'JOYCE 就以斯')
        self.assertEqual(title, '做我的初恋 (纯爱不插电)')
        self.assertEqual(artist, 'JOYCE 就以斯')


class TimelineTests(unittest.TestCase):
    def test_interpolates_reported_position_and_bounds(self):
        now = datetime(2026, 1, 1, tzinfo=timezone.utc)
        timeline = SimpleNamespace(start_time=timedelta(), end_time=timedelta(seconds=200),
            position=timedelta(seconds=50), last_updated_time=now-timedelta(seconds=10))
        self.assertEqual(module.timeline_progress(timeline, now), 30)
        timeline.position = timedelta(seconds=300)
        self.assertEqual(module.timeline_progress(timeline, now), 100)
    def test_spotify_session_includes_progress(self):
        now = datetime.now(timezone.utc)
        timeline = SimpleNamespace(start_time=timedelta(), end_time=timedelta(seconds=100),
            position=timedelta(seconds=25), last_updated_time=now)
        class Session:
            source_app_user_model_id = 'Spotify.exe'
            def get_playback_info(self): return SimpleNamespace(playback_status=4)
            async def try_get_media_properties_async(self):
                return SimpleNamespace(title='Song', artist='Artist')
            def get_timeline_properties(self): return timeline
        manager = SimpleNamespace(get_sessions=lambda: [Session()])
        title, artist, progress = asyncio.run(module.spotify_track(manager, 4))
        self.assertEqual((title, artist), ('Song', 'Artist'))
        self.assertIn(progress, (25, 26))
    def test_missing_duration_has_no_percentage(self):
        now = datetime(2026, 1, 1, tzinfo=timezone.utc)
        timeline = SimpleNamespace(start_time=timedelta(), end_time=timedelta(),
            position=timedelta(), last_updated_time=now)
        self.assertIsNone(module.timeline_progress(timeline, now))
        self.assertIsNone(module.timeline_progress(None, now))

if __name__ == '__main__': unittest.main()
