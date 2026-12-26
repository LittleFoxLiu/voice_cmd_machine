"""Prepare Spotify song metadata for the OLED's GB2312 Chinese fonts."""

from opencc import OpenCC

import song_special_cases


class SongText:
    def __init__(self):
        # Keep one converter and its phrase dictionaries for the sender lifetime.
        self._converter = OpenCC("t2s.json")

    def for_display(self, title, artist):
        return self._simplify(title), self._simplify(artist)

    def _simplify(self, text):
        simplified = self._converter.convert(text)
        if song_special_cases.needs_replacements(simplified):
            return song_special_cases.apply_replacements(simplified)
        return simplified
