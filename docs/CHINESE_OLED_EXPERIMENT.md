# Chinese song text experiment

Branch: `feature/chinese-song-oled`, based on merged `main` at `06ed158`.

On a track change the Windows sender runs the title and artist through
`laptop_ble/song_text.py` using OpenCC's offline `t2s.json` dictionaries. Only fields matching a rule
in laptop_ble/song_special_cases.py call the replacement handler. It maps
the unsupported pronoun U+59B3 to U+4F60 for display. The original Spotify
text stays in the log. The sender then encodes the display copy as UTF-8. BLE v2
assembles each bounded field before validating UTF-8 and dispatching `song`.
The song animation uses its existing Adafruit glyph renderer for ASCII lines.
A line containing non-ASCII bytes calls `src/output/chinese/chinese_text.cpp`,
which draws into the same OLED framebuffer. The song title uses the WenQuanYi
16px GB2312 font; the artist keeps the earlier 12px GB2312 font. Both lines
keep their one-line marquee and bounded page transfers. Missing font glyphs
draw `?` at a stable width.

Both font tables together exceed 500 KiB. The firmware exceeded the default
1,280 KiB application slot. The standard `min_spiffs.csv` layout provides two
1,920 KiB slots, keeps the original NVS location and reduces SPIFFS to 128 KiB.

The conversion and BLE packet tests run with the Spotify virtual environment:
`.venv-spotify\Scripts\python.exe -m unittest discover -s test -p "test_*music.py"`.
Eight sampled title/artist pairs from the sender logs had matching Chinese
glyphs in the respective font tables after conversion and packet reassembly.
Rare characters and emoji can still lack glyphs. Check actual legibility on
the physical OLED.

References:
- https://github.com/BYVoid/OpenCC
- https://github.com/olikraus/U8g2_for_Adafruit_GFX
- https://github.com/olikraus/U8g2_for_Adafruit_GFX/blob/master/examples/Shennong_IL9341/Shennong_IL9341.ino
- https://github.com/larryli/u8g2_wqy
