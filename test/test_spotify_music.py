import asyncio
import importlib.util
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace
import sys
import unittest

scripts = Path(__file__).resolve().parents[1] / 'scripts'
sys.path.insert(0, str(scripts))
spec = importlib.util.spec_from_file_location('spotify_music', scripts / 'spotify_music.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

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
