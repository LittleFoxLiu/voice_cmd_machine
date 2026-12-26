"""OLED fallbacks applied to display copies after OpenCC's t2s conversion."""
import re

# The two GB2312 fonts omit these variants and punctuation marks.
REPLACEMENTS = {
    "妳": "你", "牠": "它", "簷": "檐", "痺": "痹",
    "⋯": "...", "—": "-", "–": "-",
}
# 祇 can also mean a deity. Match the adverb in familiar phrases only,
# protecting compounds even across boundaries such as 神祇有 or 地祇是.
_ONLY = r"(?<![神地灵天])祇(?=有|是|想|要|能|好|剩|会|为|愿|爱|怕|得|不过|知道|希望)"
# Use 零 in numbers, preserving a standalone circle or stylized name.
_DIGITS = "零〇一二三四五六七八九十0-9"
_ZERO = rf"(?<=[{_DIGITS}])〇|〇(?=[{_DIGITS}])"
# 搆 can also mean reaching for something, e.g. 搆不著.
_STRUCTURE = r"(?<=[结虚建架重解])搆|搆(?=图|造|成|思)"
_CONTEXT = {"祇": "只", "〇": "零", "搆": "构"}
_OUTPUT = {**REPLACEMENTS, **_CONTEXT}
_SIMPLE = "[" + re.escape("".join(REPLACEMENTS)) + "]"
_PATTERN = re.compile("|".join((_SIMPLE, _ONLY, _ZERO, _STRUCTURE)))


def needs_replacements(text):
    return _PATTERN.search(text) is not None


def apply_replacements(text):
    return _PATTERN.sub(lambda match: _OUTPUT[match[0]], text)
