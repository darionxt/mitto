"""Tests of Chrome's rule for the fonts of characters that a page's own font has not."""

from pathlib import Path

import pytest

from tools.fonts.chrome_fallback import Characters, ChromeFallback, FallbackFamily, Lists

PPUCD = """\
# Comments and other lines are passed over.
value;blk;ASCII;Basic_Latin
value;blk;Arrows;Arrows
value;blk;CJK_Symbols;CJK_Symbols_And_Punctuation
value;blk;Dingbats;Dingbats
value;blk;Misc_Pictographs;Miscellaneous_Symbols_And_Pictographs
value;blk;Shorthand;Shorthand_Format_Controls
value;sc;Hani;Han
value;sc;Thai;Thai
value;sc;Zyyy;Common
block;0000..007F;blk=ASCII;sc=Zyyy;gc=Po
cp;0031;Emoji;na=DIGIT ONE
cp;00AD;DI;gc=Cf;sc=Zyyy
block;0E00..0E7F;blk=Thai;sc=Thai;gc=Lo
block;2190..21FF;blk=Arrows;sc=Zyyy;gc=Sm
block;2700..27BF;blk=Dingbats;sc=Zyyy;gc=So
cp;2764;Emoji;na=HEAVY BLACK HEART
block;3000..303F;blk=CJK_Symbols;sc=Zyyy;gc=Po
cp;3164;DI;gc=Lo;sc=Hang
block;4E00..9FFF;blk=CJK;sc=Hani;gc=Lo
unassigned;9FFD..9FFF
cp;E000..F8FF;gc=Co;sc=Zzzz
block;1BCA0..1BCAF;blk=Shorthand;DI;gc=Cf;sc=Zyyy
block;1F300..1F5FF;blk=Misc_Pictographs;sc=Zyyy;gc=So
cp;1F3FB..1F3FF;EMod;EPres;Emoji
cp;1F600;EPres;Emoji
"""

FALLBACK_SOURCE = """\
  static const char* const kSimplifiedHanFonts[] = {
      "Noto Sans SC", "Microsoft YaHei", "simsun"};  // "Not A Font" in a comment
  static const char* const kThaiFonts[] = {"Tahoma",
                                           "Leelawadee UI"};
  static const ScriptToFontFamilies kScriptToFontFamilies[] = {
      {USCRIPT_SIMPLIFIED_HAN, kSimplifiedHanFonts},
      {USCRIPT_THAI, kThaiFonts}};
"""

CACHE_SOURCE = """\
  const static char* const kCjkFonts[] = {
      "ms pgothic",  // "another" comment
      "simsun"};
  const static char* const kCommonFonts[] = {"tahoma", "lucida sans unicode"};
"""


def _checkout(folder: Path) -> Path:
    fonts = folder / "third_party/blink/renderer/platform/fonts/win"
    fonts.mkdir(parents=True)
    (fonts / "font_fallback_win.cc").write_text(FALLBACK_SOURCE, encoding="utf-8")
    (fonts / "font_cache_skia_win.cc").write_text(CACHE_SOURCE, encoding="utf-8")
    return folder


FAMILIES = {
    "times new roman": ("TimesNewRomanPSMT", "AB1é฿"),
    "tahoma": ("Tahoma", "AB1ก฿→"),
    "leelawadee ui": ("LeelawadeeUI", "กข"),
    "microsoft yahei": ("MicrosoftYaHei", "一、\u9fff"),
    "ms pgothic": ("MS-PGothic", "一丁"),
    "segoe ui emoji": ("SegoeUIEmoji", "❤\U0001f600\U0001f3fb"),
    "segoe ui symbol": ("SegoeUISymbol", "❤\U0001f600\U0001f3fb"),
    "cambria math": ("CambriaMath", "←"),
}


@pytest.fixture
def chrome(tmp_path: Path) -> ChromeFallback:
    families = {
        name: FallbackFamily(postscript, frozenset(map(ord, text))) for name, (postscript, text) in FAMILIES.items()
    }
    return ChromeFallback(Lists.read(_checkout(tmp_path)), Characters(PPUCD), families)


@pytest.mark.parametrize(
    ("character", "face"),
    [
        pytest.param("A", "TimesNewRomanPSMT", id="the default font has it"),
        pytest.param("é", "TimesNewRomanPSMT", id="the default font has its parts"),
        pytest.param("­", "TimesNewRomanPSMT", id="nothing is drawn"),
        pytest.param("", "TimesNewRomanPSMT", id="private use"),
        pytest.param("ก", "Tahoma", id="the script's first family"),
        pytest.param("ข", None, id="only the script's first family on the machine counts"),
        pytest.param("一", "MicrosoftYaHei", id="Han in no language"),
        pytest.param("\u9fff", None, id="what is not assigned has no script"),
        pytest.param("丁", "MS-PGothic", id="a family that covers much, for Han"),
        pytest.param("、", "MicrosoftYaHei", id="a block's script"),
        pytest.param("←", "CambriaMath", id="a block of mathematics"),
        pytest.param("→", "Tahoma", id="a family that covers much"),
        pytest.param("❤", "SegoeUISymbol", id="an emoji that is text by default"),
        pytest.param("\U0001f600", "SegoeUIEmoji", id="an emoji in colour"),
        pytest.param("\U0001f3fb", "SegoeUISymbol", id="a skin tone alone"),
        pytest.param("ㅤ", None, id="a filler that is drawn"),
        pytest.param("\U0001bca0", None, id="a format control that is drawn"),
        pytest.param("✁", None, id="no family has it"),
    ],
)
def test_the_face_of_a_character(chrome: ChromeFallback, character: str, face: str | None) -> None:
    assert chrome.face(ord(character)) == face


def test_lists_that_moved_are_an_error(tmp_path: Path) -> None:
    checkout = _checkout(tmp_path)
    source = checkout / "third_party/blink/renderer/platform/fonts/win/font_fallback_win.cc"
    source.write_text("", encoding="utf-8")

    with pytest.raises(ValueError, match="no list of families by script"):
        Lists.read(checkout)
