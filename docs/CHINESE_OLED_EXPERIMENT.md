# Chinese song text experiment

Branch: `feature/chinese-song-oled`, based on merged `main` at `06ed158`.

The Windows sender now keeps BMP UTF-8 song title and artist text. BLE v2
assembles each bounded field before validating UTF-8 and dispatching `song`.
The song animation uses its existing Adafruit glyph renderer for ASCII lines.
A line containing non-ASCII bytes calls `src/output/chinese/chinese_text.cpp`,
which draws a U8g2 WenQuanYi 16px font into the same OLED framebuffer. Both
lines keep their one-line marquee and bounded page transfers. Missing font
glyphs draw `?` at a stable width.

The chosen font is `u8g2_font_wqy16_t_gb2312`; it is roughly 318 KB of flash
font data and covers GB2312. Its glyphs are about 1.33 times the prior
12px Chinese font and fit above the progress bar in the current row layout.
It does not include every traditional Chinese character or emoji. Python sender tests cover UTF-8 chunking and truncation.
Native display and protocol regression sources were updated but have not been
compiled. No firmware build or board upload has been performed for this branch.

References:
- https://github.com/olikraus/U8g2_for_Adafruit_GFX
- https://github.com/olikraus/U8g2_for_Adafruit_GFX/blob/master/examples/Shennong_IL9341/Shennong_IL9341.ino
- https://github.com/larryli/u8g2_wqy
