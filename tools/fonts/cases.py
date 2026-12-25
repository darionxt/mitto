"""What Chrome measures on the machine: families, texts, sizes and code points.

The generic, Windows and other families are those of tools/capture/probe.js's step 4, which compares a Page's widths
with Chrome's, so that the numbers here cover every run it measures. The machine's own families are added to them.
"""

import re
import unicodedata
from collections.abc import Iterable, Mapping, Sequence
from pathlib import Path
from typing import Any

# The page's default family, then the generic families, as probe.js's step 4 lists them. Not system-ui, whose font
# follows Windows' display language.
GENERIC_FAMILIES: tuple[str | None, ...] = (
    None,
    "serif",
    "sans-serif",
    "monospace",
    "cursive",
    "fantasy",
    "math",
    "emoji",
    "ui-serif",
    "ui-sans-serif",
    "ui-monospace",
    "ui-rounded",
)

# Windows 11's families that every installation has, and the names of their other faces that pages try.
WINDOWS_FAMILIES = (
    "Arial", "Arial Black", "Bahnschrift", "Calibri", "Calibri Light", "Cambria", "Cambria Math", "Candara",
    "Cascadia Code", "Cascadia Mono", "Comic Sans MS", "Consolas", "Constantia", "Corbel", "Courier New", "Ebrima",
    "Franklin Gothic Medium", "Gabriola", "Gadugi", "Georgia", "HoloLens MDL2 Assets", "Impact", "Ink Free",
    "Javanese Text", "Leelawadee UI", "Lucida Console", "Lucida Sans Unicode", "Malgun Gothic", "Marlett",
    "Microsoft Himalaya", "Microsoft JhengHei", "Microsoft New Tai Lue", "Microsoft PhagsPa", "Microsoft Sans Serif",
    "Microsoft Tai Le", "Microsoft YaHei", "Microsoft YaHei UI", "Microsoft Yi Baiti", "MingLiU-ExtB",
    "Mongolian Baiti", "MS Gothic", "MS PGothic", "MS UI Gothic", "MV Boli", "Myanmar Text", "Nirmala UI", "NSimSun",
    "Palatino Linotype", "Segoe Fluent Icons", "Segoe MDL2 Assets", "Segoe Print", "Segoe Script", "Segoe UI",
    "Segoe UI Black", "Segoe UI Emoji", "Segoe UI Historic", "Segoe UI Light", "Segoe UI Semibold",
    "Segoe UI Semilight", "Segoe UI Symbol", "Segoe UI Variable", "Segoe UI Variable Display",
    "Segoe UI Variable Small", "Segoe UI Variable Text", "SimSun", "Sitka", "Sitka Text", "Sylfaen", "Symbol", "Tahoma",
    "Times New Roman", "Trebuchet MS", "Verdana", "Webdings", "Wingdings", "Yu Gothic", "Yu Gothic UI",
)  # fmt: skip

# Where Microsoft's "Windows 10 font list" differs from Windows 11's: it lacks the first families, which a program can
# bring all the same, and has Sitka's optical sizes as static faces. The optional features of both bring the same
# families. SimSun-ExtG isn't on that list either, but a clean installation of 22H2 has it once it is updated
# (19045.6456), so it counts as Windows 10's.
_NOT_OF_WINDOWS_10 = frozenset(
    {
        "Cascadia Code",
        "Cascadia Mono",
        "MingLiU_MSCS-ExtB",
        "Nirmala Text",
        "Sans Serif Collection",
        "Segoe Fluent Icons",
        "Segoe UI Variable",
        "Segoe UI Variable Display",
        "Segoe UI Variable Small",
        "Segoe UI Variable Text",
    }
)
_SITKA_OF_WINDOWS_10 = frozenset(
    {"Sitka Banner", "Sitka Display", "Sitka Heading", "Sitka Small", "Sitka Subheading", "Sitka Text"}
)

_OF_WINDOWS_11 = frozenset(
    {
        *WINDOWS_FAMILIES,
        "Microsoft JhengHei UI",
        "MingLiU_HKSCS-ExtB",
        "MingLiU_MSCS-ExtB",
        "Nirmala Text",
        "PMingLiU-ExtB",
        "Sans Serif Collection",
        "SimSun-ExtB",
        "SimSun-ExtG",
    }
)

# The families that a Machine claims, by name ID 1 or 16, for each folder of data: those that every installation of that
# Windows has. The faces of any other family are listed and not read.
CLAIMED_FAMILIES: Mapping[str, frozenset[str]] = {
    "windows_10": _OF_WINDOWS_11 - _NOT_OF_WINDOWS_10 | _SITKA_OF_WINDOWS_10,
    "windows_11": _OF_WINDOWS_11,
}

_FIRST_BUILD_OF_WINDOWS_11 = 22000

# Names that pages try which Windows 11 has not, or has under another name, and one that no machine has.
OTHER_FAMILIES = (
    "Helvetica", "Helvetica Neue", "Times", "Courier", "Roboto", "Open Sans", "Noto Sans", "Ubuntu", "DejaVu Sans",
    "Liberation Sans", "Menlo", "Monaco", "SF Pro Text", "-apple-system", "BlinkMacSystemFont", "Apple Color Emoji",
    "Aptos", "Century Gothic", "Garamond", "Book Antiqua", "Arial Narrow", "Arial Nova", "mitto-no-such-font",
)  # fmt: skip

# Every family that Windows 11's optional font features bring, for a language or for Europe, from Microsoft's "Windows 11
# font list", with each name that a feature's family is asked for by; and the Noto families for Chinese, Japanese and
# Korean that Windows 11 got after that list, from Chrome's default fonts for Windows. The Machine claims none of them.
FEATURE_FAMILIES = (
    "Aharoni", "Aldhabi", "Andalus", "Angsana New", "AngsanaUPC", "Aparajita", "Arabic Typesetting", "Arial Nova",
    "Arial Nova Cond", "Batang", "BatangChe", "BIZ UDGothic", "BIZ UDMincho", "BIZ UDPGothic", "BIZ UDPMincho",
    "Browallia New", "BrowalliaUPC", "Cordia New", "CordiaUPC", "DaunPenh", "David", "DengXian", "DFKai-SB",
    "DilleniaUPC", "DokChampa", "Dotum", "DotumChe", "Estrangelo Edessa", "EucrosiaUPC", "Euphemia", "FangSong",
    "FrankRuehl", "FreesiaUPC", "Gautami", "Georgia Pro", "Georgia Pro Cond", "Gill Sans Nova", "Gill Sans Nova Cond",
    "Gisha", "Gulim", "GulimChe", "Gungsuh", "GungsuhChe", "IrisUPC", "Iskoola Pota", "JasmineUPC", "KaiTi", "Kalinga",
    "Kartika", "Khmer UI", "KodchiangUPC", "Kokila", "Lao UI", "Latha", "Leelawadee", "Levenim MT", "LilyUPC", "Mangal",
    "Meiryo", "Meiryo UI", "Microsoft Uighur", "MingLiU", "MingLiU_HKSCS", "Miriam", "Miriam Fixed", "MoolBoran",
    "MS Mincho", "MS PMincho", "Narkisim", "Neue Haas Grotesk Text Pro", "Noto Sans JP", "Noto Sans KR", "Noto Sans SC",
    "Noto Sans TC", "Noto Serif JP", "Noto Serif KR", "Noto Serif SC", "Noto Serif TC", "Nyala", "Plantagenet Cherokee",
    "PMingLiU", "Raavi", "Rockwell Nova", "Rockwell Nova Cond", "Rod", "Sakkal Majalla", "Sanskrit Text",
    "Shonar Bangla", "Shruti", "SimHei", "Simplified Arabic", "Simplified Arabic Fixed", "Traditional Arabic", "Tunga",
    "UD Digi Kyokasho N-B", "UD Digi Kyokasho N-R", "UD Digi Kyokasho NK-B", "UD Digi Kyokasho NK-R",
    "UD Digi Kyokasho NP-B", "UD Digi Kyokasho NP-R", "Urdu Typesetting", "Utsaah", "Vani", "Verdana Pro",
    "Verdana Pro Cond", "Vijaya", "Vrinda", "Yu Mincho",
)  # fmt: skip

# probe.js's runs, then letters of other scripts, which shape beyond pairs.
TEXTS = (
    "mmmmmmmmmmlli",
    "The quick brown fox jumps over the lazy dog 0123456789",
    "AVAWAY To Ty Yo LT P. F, r.",
    "office affluent fi fl ffi",
    "Wi Ŵ ñ é ß Ж я Ω λ",
    "\U0001f600\U0001f44d\U0001f3fd\U0001f468‍\U0001f469‍\U0001f467❤️\U0001f1fa\U0001f1f8",
    "".join(chr(c) for c in range(0x20, 0x7F)),
    "的一是不了人我在有他这为之大来以个中上们永国和",
    "あいうえおアイウエオ。、「」",
    "안녕하세요 세계",
    "مرحبا بالعالم",
    "שלום עולם",
    "สวัสดีชาวโลก",
    "नमस्ते दुनिया",
)

# The run of Han alone, which no case holds a family to, since its font goes by more than the family.
HAN_TEXT = 7

# Sizes in CSS pixels, and the device sizes of probe.js, which it reaches at every scale with a margin of 0.004.
CSS_SIZES = (9.0, 12.0, 13.0, 13.333333, 16.0, 16.5, 20.0, 24.0, 72.0)
DEVICE_SIZES = (16.0, 72.0)
DEVICE_SIZE_MARGIN = 0.004

# How the text of a vertical line stands, by `text-orientation`, and the case that checks how it stands sideways, where
# its advances are those of horizontal text: a size, whether it is a device size, a weight, a style and the orientation.
ORIENTATIONS = ("upright", "mixed")
SIDEWAYS = (16.0, False, 400, "normal", "sideways")

# What a style can do to the glyphs or to the places between them, and the sizes it is measured at.
SETTINGS = (
    ("letter-spacing", "1.5px"),
    ("letter-spacing", "-0.7px"),
    ("word-spacing", "3.3px"),
    ("font-kerning", "none"),
    ("font-variant-ligatures", "none"),
    ("text-rendering", "optimizeSpeed"),
)
SETTING_SIZES = (16.0, 72.0)

# Features that a style turns off or on by their tags, in the families that a Machine claims. The first case asks for
# none, so its widths are those that the other sections have of the same texts and fonts.
FEATURE_SETTINGS = tuple(
    ("font-feature-settings", value) for value in ("normal", '"kern" 0', '"liga" 0', '"calt" 0', '"halt"', '"hwid"')
)
# Then full-width punctuation, which `halt` and `hwid` make half as wide. Full-width letters are no case: as with Han, the
# font that draws them goes by more than the family.
FEATURE_TEXTS = (
    *(text for index, text in enumerate(TEXTS) if index != HAN_TEXT),
    "「あ」、（ア）。［イ］・『ウ』：；！？",  # noqa: RUF001
)

WEIGHTS = (100, 200, 300, 400, 500, 600, 700, 800, 900)
STYLES = ("normal", "italic")

# What a face's metrics are read at, in CSS pixels: every weight and style at the first size, the usual ones at all.
METRIC_SIZES = (100.0, *CSS_SIZES)

# Device sizes at which the fonts with bitmap strikes are measured character by character, at scale 1: every quarter
# pixel, to show how a size between whole pixels measures.
STRIKE_SIZES = tuple(4 + step / 4 for step in range(81))
STRIKE_TEXT = "".join(chr(c) for c in range(0x21, 0x7F))

# What Blink reads off the end of a family's name when no family has the name: a weight, or a width.
FAMILY_SUFFIXES = (
    "Thin", "ExtraLight", "UltraLight", "Light", "Regular", "Medium", "DemiBold", "SemiBold", "ExtraBold", "UltraBold",
    "Black", "Heavy", "UltraCondensed", "ExtraCondensed", "Condensed", "Narrow", "SemiCondensed", "SemiExpanded",
    "Expanded", "ExtraExpanded", "UltraExpanded",
)  # fmt: skip

# Weights between and beyond the hundreds, the widths of `font-stretch` but the normal one, and slants by angle.
OTHER_WEIGHTS = (1, 50, 150, 250, 350, 450, 549, 550, 599, 650, 750, 850, 950, 1000)
MATCHED_WEIGHTS = tuple(sorted({1, *range(50, 1000, 50), 999, *OTHER_WEIGHTS}))
STRETCHES = (50.0, 62.5, 75.0, 87.5, 112.5, 125.0, 150.0, 200.0)
SLANTS = ("oblique", "oblique 5deg", "oblique 20deg", "oblique -10deg")

# Code points of Han and Hangul, which fall back by script and language: they are not measured one by one, and one in
# `HAN_STEP` is a sample. The compatibility ideographs are no part of them, since Chrome's lists leave many of them to
# DirectWrite: each is measured, and in the languages of Chinese, Japanese and Korean too.
HAN_AND_HANGUL = (
    (0x1100, 0x11FF),
    (0x3130, 0x318F),
    (0x3400, 0x4DBF),
    (0x4E00, 0x9FFF),
    (0xA960, 0xA97F),
    (0xAC00, 0xD7AF),
    (0xD7B0, 0xD7FF),
    (0x20000, 0x2F7FF),
    (0x30000, 0x3FFFF),
)
COMPATIBILITY_IDEOGRAPHS = ((0xF900, 0xFAFF), (0x2F800, 0x2FA1F))
HAN_LANGUAGES = ("en", "ja", "zh-Hans", "zh-Hant", "zh-HK", "ko")
HAN_STEP = 256

# The languages, generic families and styles of the fallback samples. One in `SAMPLE_STEP` of the other code points
# is sampled.
SAMPLE_LANGUAGES = (None, "en", "ja", "zh-Hans", "zh-Hant", "zh-HK", "ko", "ar", "he", "th", "hi")
SAMPLE_FAMILIES: tuple[str | None, ...] = (None, "serif", "sans-serif", "monospace")
SAMPLE_STEP = 64

# Characters that no font has: one that Unicode has not assigned, and two that it never will.
MISSING_CHARACTERS = (0x0378, 0xFFFF, 0x10FFFF)
MISSING_SIZE = 100.0

NO_SUCH_FAMILY = "mitto-no-such-font"

# The version of Unicode's list of emoji that the data was measured with.
EMOJI_VERSION = (17, 0)


# A letter joins this on either side as it joins another letter, and it has no width.
JOINER = "\u200d"
# The blocks of Arabic's letters, whose forms are measured one by one, and the letters that make one glyph with a lam.
ARABIC_LETTERS = (*range(0x0620, 0x0700), *range(0x0750, 0x0780))
LAM = "\u0644"
ALEFS = "\u0622\u0623\u0625\u0627"
# Words, the last of them with marks.
ARABIC_WORDS = ("السلام عليكم", "لا إله إلا الله", "مَرْحَبًا")
# The sides on which a presentation form joins a letter, by what Unicode calls its decomposition.
JOINED_SIDES = {
    "<isolated>": (False, False),
    "<final>": (True, False),
    "<medial>": (True, True),
    "<initial>": (False, True),
}


def joined_texts(covered: Iterable[int]) -> list[str]:
    """Each Arabic letter among the characters `covered`, alone and as it joins one before it, after it or both, then
    lam with each alef, and words."""
    of_font = set(covered)
    letters = [chr(c) for c in ARABIC_LETTERS if c in of_font and unicodedata.category(chr(c)) == "Lo"]
    letters += [LAM + alef for alef in ALEFS if {ord(LAM), ord(alef)} <= of_font]
    texts = [JOINER * before + letter + JOINER * after for letter in letters for before, after in JOINED_SIDES.values()]
    return [*texts, *(word for word in ARABIC_WORDS if {ord(c) for c in word} <= of_font)]


def is_control(code_point: int) -> bool:
    return code_point < 0x20 or 0x7F <= code_point < 0xA0


def in_han_or_hangul(code_point: int) -> bool:
    return any(first <= code_point <= last for first, last in HAN_AND_HANGUL)


def compatibility_ideographs(covered: Iterable[int]) -> list[int]:
    return [c for c in sorted(covered) if any(first <= c <= last for first, last in COMPATIBILITY_IDEOGRAPHS)]


def fallback_code_points(covered: Iterable[int]) -> tuple[list[int], list[int]]:
    """The code points that fall back one by one, and the samples of the rest, from what the faces cover.

    The samples are one in `SAMPLE_STEP` of the first and one in `HAN_STEP` of Han and Hangul.
    """
    each: list[int] = []
    han: list[int] = []
    for code_point in sorted(set(covered)):
        if is_control(code_point) or 0xD800 <= code_point <= 0xDFFF:
            continue
        (han if in_han_or_hangul(code_point) else each).append(code_point)
    return each, [*each[::SAMPLE_STEP], *han[::HAN_STEP]]


def emoji_sequences(emoji_test: Path) -> list[str]:
    """Every sequence of Unicode's emoji-test.txt, in its order.

    Raises ValueError for a list older than the data's, such as the one of ICU's own tests, which has few of them.
    """
    text = emoji_test.read_text(encoding="utf-8")
    version = re.search(r"^# Version: (\d+)\.(\d+)$", text, re.MULTILINE)
    if version is None or (int(version[1]), int(version[2])) < EMOJI_VERSION:
        raise ValueError(f"{emoji_test} is not Unicode's list of emoji {'.'.join(map(str, EMOJI_VERSION))} or later")
    out: list[str] = []
    line_form = re.compile(r"^([0-9A-F ]+?)\s*;")
    for line in text.splitlines():
        match = line_form.match(line)
        if match:
            out.append("".join(chr(int(c, 16)) for c in match.group(1).split()))
    return out


def unique[T](items: Iterable[T]) -> list[T]:
    seen: set[T] = set()
    out: list[T] = []
    for item in items:
        if item not in seen:
            seen.add(item)
            out.append(item)
    return out


def windows_of(windows: Mapping[str, Any] | None) -> int:
    """10 or 11, by the `windows` that `collect` read: 11 where it read none."""
    return 11 if windows is None or int(windows["CurrentBuild"]) >= _FIRST_BUILD_OF_WINDOWS_11 else 10


def claimed_families(windows: Mapping[str, Any] | None) -> frozenset[str]:
    """The families that a Machine claims of the `windows` that `collect` read."""
    return CLAIMED_FAMILIES[f"windows_{windows_of(windows)}"]


def families(installed: Sequence[str]) -> list[str | None]:
    """Every family whose runs and metrics Chrome measures: probe.js's and the machine's own."""
    return unique([*GENERIC_FAMILIES, *WINDOWS_FAMILIES, *OTHER_FAMILIES, *sorted(installed)])


def names(installed: Sequence[str]) -> list[str]:
    """Every name that local() and document.fonts.check() are asked about."""
    return unique([*WINDOWS_FAMILIES, *OTHER_FAMILIES, *FEATURE_FAMILIES, *sorted(installed)])
