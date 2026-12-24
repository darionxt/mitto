"""Tests of what tools/fonts writes of a Windows machine's numbers, and of what it leaves out or refuses."""

import copy
import json
from pathlib import Path
from typing import Any

import pytest

from tools.fonts.cases import CLAIMED_FAMILIES
from tools.fonts.chrome_fallback import Characters, Lists
from tools.fonts.diff import changes
from tools.fonts.write import (
    Gathered,
    blank_when_missing,
    directwrite_fallback,
    emoji,
    face,
    file_list,
    fold_fallback,
    kerning,
    missing_heights,
    strikes,
    write,
)

CLAIMED = CLAIMED_FAMILIES["windows_11"]
# The characters that HanKerning looks at first.
TRIM_CHARACTERS = (0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF1A, 0xFF1B, 0x201C, 0x2018, 0x201D, 0x2019)
OTHER_NAME = "Mitto Sans"
METRICS: dict[str, Any] = {
    "units_per_em": 1000,
    "box": [0, -200, 1000, 800],
    "mac_style": 0,
    "hhea": [800, -200, 0],
    "os2": {
        "version": 4,
        "weight": 400,
        "width": 5,
        "selection": 64,
        "typo": [800, -200, 0],
        "win": [800, 200],
        "x_height": 500,
        "cap_height": 700,
        "average_width": 500,
        "strikeout": [50, 250],
    },
    "post": {"underline": [-100, 50], "fixed_pitch": False},
}


def _numbers(family: str, postscript: str, text: str, advance: int = 500) -> dict[str, Any]:
    names = {"1": family, "2": "Regular", "4": family, "6": postscript}
    return {
        "names": {name_id: [[1033, name]] for name_id, name in names.items()},
        "refused_names": [],
        "revision": 1.50001,
        "metrics": copy.deepcopy(METRICS),
        "bitmaps": {"strikes": []},
        "symbol": False,
        "advances": [[ord(character), [advance]] for character in sorted(text)],
        "missing": 700,
        "marks": [],
        "kerning": None,
        "ligatures": None,
        "swaps": None,
        "unheld": {},
        "trim": None,
        "vertical_trim": None,
        "vertical": None,
        "color": [],
        "variation": None,
    }


FACES = {
    "times-0": _numbers("Times New Roman", "TimesNewRomanPSMT", "AB"),
    "seguiemj-0": _numbers("Segoe UI Emoji", "SegoeUIEmoji", "\U0001f600\U0001f468\U0001f469️", 1000),
    "tahoma-0": _numbers("Tahoma", "Tahoma", "กข"),
    "symbol-0": _numbers("Segoe UI Symbol", "SegoeUISymbol", "ࠀࠁ"),
}
FACES["seguiemj-0"]["ligatures"] = {
    "scripts": {"DFLT": {"ccmp": [0]}},
    "lookups": {"0": {"ignore_marks": False, "sequences": [[[0x1F468, 0x1F469], 1000, 0x110000]]}},
}
# A family that the Machine does not claim, with a name in another language and a character that Chrome's lists decide.
UNCLAIMED = {"key": "mitto-0", "index": 0, "claimed": False, "names": {"1": [[1033, OTHER_NAME], [1041, "ミット"]]}}


def _write_json(path: Path, value: object) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value), encoding="utf-8")


# How wide Chrome found a character that no font has, of which the data has no family here.
MISSING: dict[str, Any] = {"cases": [], "widths": []}

# How wide Chrome found text by names in other languages and by the English ones.
OTHER_NAMES: dict[str, Any] = {
    "widths": [4700, 4883.5],
    "english_widths": [4700, 4883.5],
    "local_widths": [4700],
    "local_english_widths": [4700],
}


@pytest.fixture
def gathered(tmp_path: Path) -> Path:
    folder = tmp_path / "gathered"
    inventory: list[dict[str, Any]] = [
        {"file": f"{key[:-2]}.ttf", "folder": "Fonts", "size": 10, "sha256": f"{place:064x}", "faces": [{"key": key}]}
        for place, key in enumerate(FACES)
    ]
    inventory.append({"file": "mitto.ttf", "folder": "Fonts", "size": 9, "sha256": "f" * 64, "faces": [UNCLAIMED]})
    inventory.append({"file": "old.fon", "folder": "Fonts", "size": 8, "sha256": "e" * 64, "faces": []})
    _write_json(folder / "inventory.json", inventory)
    for key, numbers in FACES.items():
        _write_json(folder / "faces" / f"{key}.json", numbers)
    windows = {"ProductName": "A Windows", "DisplayVersion": "26H2", "CurrentBuild": "26300", "UBR": 7}
    _write_json(folder / "system.json", {"windows": windows, "substitutes": {"Mitto Old": OTHER_NAME}})
    _write_json(folder / "gdi.json", {})
    _write_json(folder / "families.json", [])
    _write_json(folder / "chrome/browser-1.json", {"product": "Chrome/157.0.8103.39"})
    _write_json(
        folder / "chrome/emoji-1.json",
        {
            "size": 1000.0,
            "sequences": ["\U0001f600️", "\U0001f468\U0001f469", "\U0001f469\U0001f468", "A"],
            "emoji": [1000, 1000, 1300, 500],
            "fonts": [[["Segoe UI Emoji", "SegoeUIEmoji", 1]]] * 3 + [[["Times New Roman", "TimesNewRomanPSMT", 1]]],
        },
    )
    _write_json(folder / "chrome/metrics-1.json", {"cases": [], "metrics": []})
    _write_json(folder / "chrome/other-names-1.json", OTHER_NAMES)
    _write_json(folder / "chrome/missing-1.json", MISSING)
    _write_json(folder / "chrome/fallback-1.json", _fallback("Aกขࠀࠁࠂ", FALLBACK_FACES))
    return folder


# Chrome takes U+0E02 from the machine's other family, and gives U+0802, which no font has, its default font.
FALLBACK_FACES = ["TimesNewRomanPSMT", "Tahoma", "MittoSans", "SegoeUISymbol", "SegoeUISymbol", "TimesNewRomanPSMT"]


def _fallback(text: str, faces: list[str]) -> dict[str, Any]:
    return {"code_points": [ord(c) for c in text], "fonts": [[["A Family", postscript, 1]] for postscript in faces]}


LISTS = Lists({"THAI": ("mitto sans", "tahoma")}, (), ("tahoma",))
CHARACTERS = Characters(
    "value;sc;Thai;Thai\nvalue;sc;Samr;Samaritan\nblock;0000..007F;sc=Latn\n"
    "block;0800..083F;sc=Samr\nblock;0E00..0E7F;sc=Thai"
)


def test_only_the_families_that_the_machine_claims_are_listed(gathered: Path) -> None:
    found = file_list(Gathered(gathered))

    assert found["windows"] == {"release": "26H2", "build": 26300}
    assert found["chrome"] == "157.0.8103.39"
    assert [entry["file"] for entry in found["files"]] == ["times.ttf", "seguiemj.ttf", "tahoma.ttf", "symbol.ttf"]
    assert found["files"][0] == {"file": "times.ttf", "size": 10, "sha256": "0" * 64, "faces": ["times-0"]}


def test_a_face_keeps_its_numbers_and_its_names_in_us_english() -> None:
    numbers = copy.deepcopy(FACES["tahoma-0"])
    numbers["names"]["2"].append([1041, "ミット"])

    found = face(numbers, {}, CLAIMED)

    assert found["names"] == {"family": "Tahoma", "style": "Regular", "full": "Tahoma", "postscript": "Tahoma"}
    assert found["revision"] == 1.5
    assert found["advances"] == [[0x0E01, [500]], [0x0E02, [500]]]
    assert found["missing"] == 700
    assert found["metrics"] == METRICS
    assert found.keys() == {"names", "revision", "metrics", "advances", "missing", "marks"}


def test_a_face_s_names_in_every_other_language_are_kept_alike() -> None:
    """In the order of their texts, so that the data says nothing of a language, such as the machine's."""
    numbers = copy.deepcopy(FACES["tahoma-0"])
    numbers["names"]["1"] += [[1042, "ミット"], [1041, "ミット"], [1027, "Tahoma"], [1031, "Mitto Schmal"]]
    numbers["names"]["4"] += [[1031, "Mitto Fett"], [1027, "Mitto Negreta"]]
    numbers["names"]["6"].append([1041, "Tahoma"])
    numbers["names"]["16"] = [[1033, "Tahoma"], [1041, "ミ"]]

    names = face(numbers, {}, CLAIMED)["names"]

    assert names["other_families"] == ["Mitto Schmal", "ミット"]
    assert names["other_full_names"] == ["Mitto Fett", "Mitto Negreta"]
    assert "other_postscript_names" not in names
    assert names["other_typographic_families"] == ["ミ"]


@pytest.mark.parametrize("text", ["ミット" * 22, "© ミット", "ミット https://example.com"])
def test_a_text_of_another_language_that_is_no_name_is_refused(text: str) -> None:
    numbers = copy.deepcopy(FACES["tahoma-0"])
    numbers["names"]["1"].append([1041, text])

    with pytest.raises(ValueError, match="text of name 1 is no name"):
        face(numbers, {}, CLAIMED)


@pytest.mark.parametrize(
    ("changed", "complaint"),
    [
        pytest.param({"widths": [4700, 4700]}, "another family", id="another family"),
        pytest.param({"local_widths": [None], "local_english_widths": [None]}, "no font", id="no font by local()"),
        pytest.param({"local_widths": [4800]}, "another one", id="another font by local()"),
    ],
)
def test_a_name_that_does_not_find_the_same_font_stops_the_writer(
    gathered: Path, chromium: Path, tmp_path: Path, changed: dict[str, Any], complaint: str
) -> None:
    _write_json(gathered / "chrome/other-names-1.json", OTHER_NAMES | changed)

    with pytest.raises(ValueError, match=complaint):
        write(gathered, tmp_path / "data", chromium)


def test_a_face_of_another_family_is_refused() -> None:
    with pytest.raises(ValueError, match="does not claim"):
        face(_numbers(OTHER_NAME, "MittoSans", "A"), {}, CLAIMED)


def test_a_family_of_another_windows_stops_the_writer(gathered: Path, chromium: Path, tmp_path: Path) -> None:
    _write_json(gathered / "faces/tahoma-0.json", _numbers("Cascadia Code", "CascadiaCode-Regular", "กข"))
    windows = json.loads((gathered / "system.json").read_text(encoding="utf-8"))
    windows["windows"] |= {"DisplayVersion": "22H2", "CurrentBuild": "19045"}
    _write_json(gathered / "system.json", windows)

    with pytest.raises(ValueError, match="does not claim"):
        write(gathered, tmp_path / "data", chromium)


def test_a_name_that_is_not_english_is_refused() -> None:
    with pytest.raises(ValueError, match="not one plain name"):
        face(_numbers("Tahoma", "ミット", "A"), {}, CLAIMED)


def test_an_instance_has_its_coordinates_for_names() -> None:
    numbers = _numbers("Bahnschrift", "Bahnschrift", "A")
    numbers["instance"] = {"number": 2, "coordinates": {"wght": 600.0}}

    found = face(numbers, {}, CLAIMED)

    assert found["coordinates"] == {"wght": 600.0}
    assert "names" not in found


def test_nothing_new_in_a_part_of_a_face_gets_into_the_data() -> None:
    numbers = _numbers("Tahoma", "Tahoma", "A")
    lookup: dict[str, Any] = {"ignore_marks": False, "sequences": [[[65, 66], 500, 0x110000]]}
    numbers["ligatures"] = {"scripts": {"latn": {"liga": [0]}}, "lookups": {"0": lookup}}
    numbers["swaps"] = {"scripts": {"latn": {"ccmp": [1]}}, "lookups": {"1": [[65, 500, 0x110001]]}}
    upright: dict[str, Any] = {"scripts": {"latn": {"vert": [2]}}, "lookups": {"2": [[65, 900, 0x110002]]}}
    numbers["vertical"] = _vertical(upright)
    numbers["vertical_trim"] = _vertical_trim()
    axis: dict[str, Any] = {"tag": "wght", "min": 400.0, "default": 400.0, "max": 700.0, "name": "Weight"}
    instance: dict[str, Any] = {"coordinates": {"wght": 700.0}, "subfamily": "Bold", "postscript": None}
    value: dict[str, Any] = {"format": 1, "flags": 0, "name": "Bold", "axis": "wght", "value": 700.0}
    stat: dict[str, Any] = {"axes": ["wght"], "values": [value], "elided": "Regular"}
    numbers["variation"] = {"axes": [axis], "instances": [instance], "stat": stat}
    expected = face(copy.deepcopy(numbers), {}, CLAIMED)
    metrics = numbers["metrics"]
    parts: list[dict[str, Any]] = [metrics, metrics["os2"], metrics["post"], lookup, axis, instance, value, stat]
    parts += [numbers["ligatures"], numbers["swaps"], numbers["variation"], numbers["vertical"], upright]
    parts += [numbers["vertical_trim"], upright["scripts"]["latn"]]
    parts += [numbers[name]["scripts"]["latn"] for name in ("ligatures", "swaps")]
    for part in parts:
        part["new"] = "mitto"

    assert face(numbers, {}, CLAIMED) == expected


def _vertical(swaps: dict[str, Any] | None) -> dict[str, Any]:
    return {"ascent": 500, "descent": -500, "line_gap": 0, "advances": [[65, [1000]]], "swaps": swaps}


def _vertical_trim(**changed: Any) -> dict[str, Any]:
    characters = [[c, 1000, "close"] for c in TRIM_CHARACTERS]
    trim: dict[str, Any] = {"contextual": False, "alike": True, "characters": characters, "half_widths": []}
    return trim | changed


def test_the_glyphs_of_upright_text_stand_beside_its_advances() -> None:
    lookups = {"3": [[65, 900, 0x110000], [66, 1000, 65]]}
    swaps = {"scripts": {"kana": {"vert": [3]}}, "lookups": lookups}
    numbers = _numbers("Tahoma", "Tahoma", "AB") | {"vertical": _vertical(swaps)}

    assert face(numbers, {}, CLAIMED)["vertical"] == _vertical(swaps)

    # "A" itself is 1000 units high.
    lookups["3"] = [[66, 990, 65]]
    with pytest.raises(ValueError, match="two advances"):
        face(numbers, {}, CLAIMED)


def test_upright_punctuation_is_kept_as_horizontal_punctuation_is() -> None:
    trim = _vertical_trim(half_widths=[[0x3001, -500], [0x3002, -500], [0x110000, -510]])
    numbers = _numbers("Tahoma", "Tahoma", "A") | {"vertical_trim": trim}

    assert face(numbers, {}, CLAIMED)["vertical_trim"] == {
        "contextual": False,
        "ink": [[c, "close"] for c in sorted(TRIM_CHARACTERS)],
        "half_widths": [[-510, [0x110000]], [-500, [[0x3001, 0x3002]]]],
    }


@pytest.mark.parametrize(
    ("trim", "complaint"),
    [
        pytest.param(_vertical_trim(alike=False), "script to script", id="by script"),
        pytest.param(_vertical_trim(contextual=True), "what is beside it", id="by what is beside it"),
        pytest.param(
            _vertical_trim(characters=[[c, 1000 + (c == 0x3002), "close"] for c in TRIM_CHARACTERS]),
            "several advances",
            id="by advance",
        ),
    ],
)
def test_upright_punctuation_that_the_data_cannot_say_is_refused(trim: dict[str, Any], complaint: str) -> None:
    with pytest.raises(ValueError, match=complaint):
        face(_numbers("Tahoma", "Tahoma", "A") | {"vertical_trim": trim}, {}, CLAIMED)


def test_a_face_says_whether_it_has_classes_of_glyphs() -> None:
    """Without them HarfBuzz takes Unicode's marks, and with them the font's, though it may have none."""
    assert face(_numbers("Tahoma", "Tahoma", "A"), {}, CLAIMED)["marks"] == []
    assert "marks" not in face(_numbers("Tahoma", "Tahoma", "A") | {"marks": None}, {}, CLAIMED)


def test_heights_that_a_table_lacks_are_those_that_chrome_measures() -> None:
    numbers = _numbers("Tahoma", "Tahoma", "A")
    measured = {
        "cases": [["Tahoma", 100.0, 400, "italic"], ["Tahoma", 100.0, 400, "normal"]],
        "metrics": [{"ex": 1.0, "cap": 1.0}, {"ex": 5210.0, "cap": 7330.0}],
    }
    assert missing_heights(numbers, measured) == {}

    numbers["metrics"]["os2"] |= {"x_height": None, "cap_height": 0}
    heights = missing_heights(numbers, measured)

    assert heights == {"x_height": 521, "cap_height": 733}
    assert face(numbers, heights, CLAIMED)["metrics"]["os2"] == METRICS["os2"] | heights


@pytest.mark.parametrize(
    ("metrics", "complaint"),
    [
        pytest.param({"cases": [], "metrics": []}, "did not measure", id="no measurement"),
        pytest.param(
            {"cases": [["Tahoma", 100.0, 400, "normal"]], "metrics": [{"ex": 5214.0, "cap": 7330.0}]},
            "no whole number",
            id="not in the font's units",
        ),
    ],
)
def test_a_height_that_nothing_gives_is_refused(metrics: dict[str, Any], complaint: str) -> None:
    numbers = _numbers("Tahoma", "Tahoma", "A")
    numbers["metrics"]["os2"]["x_height"] = None

    with pytest.raises(ValueError, match=complaint):
        missing_heights(numbers, metrics)


def test_a_script_without_kerning_lookups_stays_without() -> None:
    """Chrome measures such a script with the `kern` table, so it differs from one whose lookups move nothing."""
    still = {"flag": 8, "subtables": [{"format": 1, "pairs": [[65, 86, 0, 0]], "second_value": False}]}
    moving = {"flag": 0, "subtables": [{"format": 1, "pairs": [[65, 86, -80, 0]], "second_value": False}]}
    found = kerning(
        {
            "source": "GPOS",
            "scripts": {"cyrl": [3], "grek": [3, 4], "latn": None},
            "lookups": {"3": still, "4": moving},
            "kern_table": [{"format": 0, "coverage": 1, "pairs": [[65, 87, -70]]}],
        }
    )

    assert found == {
        "scripts": {"cyrl": [], "grek": [4], "latn": None},
        "lookups": {"4": {"flag": 0, "first": [[65]], "second": [[86]], "values": [[-80]]}},
        "table": [{"first": [[65]], "second": [[87]], "values": [[-70]]}],
    }


def _strike(**changed: Any) -> dict[str, Any]:
    return {
        "sizes": [12],
        "widths": {"12": [[0x20, [3]], [0x41, [7, 6]]]},
        "bold_widths": {"12": [[0x20, [3]], [0x41, [8, 7]]]},
        "bold_design": {"0": [[0x20, 0x20]], "20": [[0x41, 0x42]]},
        "uneven": 0,
        **changed,
    }


def _strike_faces(postscript: str = "Cambria") -> dict[str, dict[str, Any]]:
    numbers = _numbers("Cambria", postscript, "")
    numbers["advances"] = [[0x20, [0]], [0x41, [500, 500]]]
    return {"cambria-0": numbers}


def test_a_strike_keeps_the_widths_that_rounding_does_not_give() -> None:
    strike = _strike(widths={"12": [[0x20, [0]], [0x41, [7, 6]]]}, bold_widths={"12": [[0x20, [0]], [0x41, [8, 7]]]})

    found = strikes({"cambria-0": strike}, _strike_faces())

    assert found == {"cambria-0": {"sizes": [12], "blank": [0x20], "widths": {"12": [[0x41, [7]]]}}}


def test_a_missing_glyph_that_a_made_up_bold_leaves_draws_nothing() -> None:
    """By family: one that stays, one that gets wider, one with a bold font of its own, which may well be as wide, and
    one without bitmaps."""
    families = [
        ["Blank", [["blank-0", 400, 5, 0, 0], ["blank-0", 700, 5, 0, 1]]],
        ["Boxed", [["boxed-0", 400, 5, 0, 0], ["boxed-0", 700, 5, 0, 1]]],
        ["Cambria", [["cambria-0", 400, 5, 0, 0], ["cambriab-0", 700, 5, 0, 0]]],
        ["Plain", [["plain-0", 400, 5, 0, 0], ["plain-0", 700, 5, 0, 1]]],
    ]
    cases = [[family, weight, 0x378] for family in ("Blank", "Boxed", "Cambria") for weight in (400, 700)]
    measured = {"cases": cases, "widths": [100, 100, 100, 102, 66, 66]}

    assert blank_when_missing(measured, families, {"blank-0", "boxed-0", "cambria-0"}) == {"blank-0"}
    assert strikes({"cambria-0": _strike()}, _strike_faces(), {"cambria-0"})["cambria-0"]["blank_missing"] is True
    assert "blank_missing" not in strikes({"cambria-0": _strike()}, _strike_faces())["cambria-0"]


def test_a_strike_whose_bold_is_not_a_pixel_wider_is_refused() -> None:
    with pytest.raises(ValueError, match="not a pixel wider"):
        strikes({"cambria-0": _strike(bold_widths={"12": [[0x20, [4]], [0x41, [9, 7]]]})}, _strike_faces())


def test_a_face_that_chrome_measures_by_design_has_no_strike_sizes() -> None:
    strike = _strike(widths={"12": [[0x20, [0]], [0x41, [7, 6]]]}, bold_widths={"12": [[0x20, [0]], [0x41, [8, 7]]]})

    found = strikes({"cambria-0": strike}, _strike_faces("SimSun-ExtB"))

    assert found == {"cambria-0": {"sizes": [], "blank": [0x20], "widths": {}}}


@pytest.mark.parametrize("part", ["ligatures", "swaps"])
def test_write_refuses_substitutions_without_their_features(part: str) -> None:
    numbers = _numbers("Arial", "ArialMT", "A")
    numbers[part] = {"scripts": {"latn": [0]}, "lookups": {"0": {}}}

    with pytest.raises(ValueError, match="without their features"):
        face(numbers, {}, CLAIMED)


def test_emoji_keep_the_sequences_that_the_faces_ligatures_do_not_give(gathered: Path) -> None:
    found = emoji(Gathered(gathered).chrome("emoji"), FACES)

    assert found == ({"face": "seguiemj-0", "sequences": [["1F469 1F468", 1300]]}, [])


def test_an_emoji_that_the_face_draws_as_several_glyphs_is_left_out() -> None:
    """Two glyphs, and one ligature beside another glyph, are as wide as the glyphs that draw them."""
    measured = {
        "size": 1000.0,
        "sequences": ["\U0001f469\U0001f468", "\U0001f468\U0001f469\U0001f600", "\U0001f600\U0001f600"],
        "emoji": [2000, 2000, 1000],
        "fonts": [[["", "SegoeUIEmoji", 1]]] * 3,
    }

    assert emoji(measured, FACES)[0]["sequences"] == [["1F600 1F600", 1000]]


def test_an_emoji_that_one_glyph_could_draw_keeps_its_row_unless_it_is_a_flag() -> None:
    numbers = copy.deepcopy(FACES["seguiemj-0"])
    narrow = "\U0001f1fa\U0001f1f8\U0001f642\U0001f643"
    numbers["advances"] += [[ord(character), [500]] for character in narrow]
    measured = {
        "size": 1000.0,
        "sequences": [narrow[:2], narrow[2:], narrow[2:] + "\U0001f600"],
        "emoji": [1000, 1000, 2000],
        "fonts": [[["", "SegoeUIEmoji", 1]]] * 3,
    }

    found, unclear = emoji(measured, {"seguiemj-0": numbers})

    assert found["sequences"] == [["1F642 1F643", 1000]]
    assert unclear == [narrow[2:]]


def test_an_emojis_ligatures_go_on_from_those_of_the_lookup_before() -> None:
    numbers = copy.deepcopy(FACES["seguiemj-0"])
    numbers["ligatures"]["scripts"] = {"DFLT": {"ccmp": [0, 1]}}
    numbers["ligatures"]["lookups"]["1"] = {
        "ignore_marks": False,
        "sequences": [[[0x110000, 0x1F600], 1200, 0x110001]],
    }
    measured = {
        "size": 1000.0,
        "sequences": ["\U0001f468\U0001f469\U0001f600"],
        "emoji": [1200],
        "fonts": [[["", "SegoeUIEmoji", 1]]],
    }

    assert emoji(measured, {"seguiemj-0": numbers})[0]["sequences"] == []


def test_an_emoji_with_a_character_that_the_face_lacks_is_no_ligature() -> None:
    measured = {
        "size": 1000.0,
        "sequences": ["\U0001f468\U000e0067"],
        "emoji": [1000],
        "fonts": [[["", "SegoeUIEmoji", 1]]],
    }

    assert emoji(measured, FACES)[0]["sequences"] == []
    with pytest.raises(ValueError, match="another width"):
        emoji(measured | {"emoji": [1300]}, FACES)


def test_the_fallback_data_holds_directwrites_answers_alone(gathered: Path) -> None:
    """Neither the characters that the lists decide, nor the one that the machine's other family took, nor a missing one."""
    answers, unanswered = directwrite_fallback(Gathered(gathered), LISTS, CHARACTERS)

    assert answers == {0x0800: "SegoeUISymbol", 0x0801: "SegoeUISymbol"}
    assert unanswered == []


def test_a_character_that_directwrite_draws_in_another_family_has_no_answer(gathered: Path) -> None:
    _write_json(gathered / "chrome/fallback-1.json", _fallback("ࠀࠁ", ["MittoSans", "SegoeUISymbol"]))

    answers, unanswered = directwrite_fallback(Gathered(gathered), LISTS, CHARACTERS)

    assert answers == {0x0801: "SegoeUISymbol"}
    assert unanswered == [0x0800]


def test_characters_in_a_row_with_one_face_are_one_row() -> None:
    faces = {0x0803: "B", 0x0800: "A", 0x0801: "A", 0x0805: "B"}

    assert fold_fallback(faces) == [[0x0800, 0x0801, "A"], [0x0803, 0x0803, "B"], [0x0805, 0x0805, "B"]]


def test_an_answer_against_chrome_s_lists_is_refused(gathered: Path) -> None:
    _write_json(gathered / "chrome/fallback-1.json", _fallback("ก", ["SegoeUISymbol"]))

    with pytest.raises(ValueError, match="against its lists"):
        directwrite_fallback(Gathered(gathered), LISTS, CHARACTERS)


@pytest.mark.parametrize("broken", [{"faces": [{"key": "a-0", "error": "TTLibError"}]}, {"error": "X", "faces": []}])
def test_a_font_that_could_not_be_read_stops_the_writer(gathered: Path, broken: dict[str, Any]) -> None:
    inventory = json.loads((gathered / "inventory.json").read_text(encoding="utf-8"))
    inventory[0] |= broken
    _write_json(gathered / "inventory.json", inventory)

    with pytest.raises(ValueError, match="could not read"):
        file_list(Gathered(gathered))


@pytest.fixture
def chromium(tmp_path: Path) -> Path:
    source = tmp_path / "src"
    fonts = source / "third_party/blink/renderer/platform/fonts/win"
    fonts.mkdir(parents=True)
    (fonts / "font_fallback_win.cc").write_text(
        'const char* const kThaiFonts[] = {"Mitto Sans", "Tahoma"};\n{USCRIPT_THAI, kThaiFonts}', encoding="utf-8"
    )
    (fonts / "font_cache_skia_win.cc").write_text(
        'char* const kCjkFonts[] = {"simsun"};\nchar* const kCommonFonts[] = {"tahoma"};', encoding="utf-8"
    )
    characters = source / "third_party/icu/source/data/unidata/ppucd.txt"
    characters.parent.mkdir(parents=True)
    characters.write_text(
        "value;sc;Thai;Thai\nblock;0000..007F;sc=Latn\nblock;0800..083F;sc=Samr\nblock;0E00..0E7F;sc=Thai", "utf-8"
    )
    return source


def test_nothing_that_only_one_machine_has_is_written(gathered: Path, chromium: Path, tmp_path: Path) -> None:
    out = tmp_path / "data"
    (out / "faces").mkdir(parents=True)
    (out / "faces/gone-0.json").write_text("{}", encoding="utf-8")

    write(gathered, out, chromium)

    written = {path.relative_to(out).as_posix(): path.read_text(encoding="utf-8") for path in out.rglob("*.json")}
    assert written.keys() == {
        *("list.json", "strikes.json", "emoji.json", "families.json", "fallback.json"),
        *(f"faces/{key}.json" for key in FACES),
    }
    everything = "".join(written.values())
    assert everything.isascii()
    for hidden in (OTHER_NAME, "MittoSans", "mitto", "A Windows", "Mitto Old", "UBR", "Fonts"):
        assert hidden not in everything


def test_a_refresh_names_what_changed(gathered: Path, chromium: Path, tmp_path: Path) -> None:
    write(gathered, tmp_path / "old", chromium)
    inventory = json.loads((gathered / "inventory.json").read_text(encoding="utf-8"))
    inventory[2] |= {"sha256": "a" * 64, "size": 15}
    del inventory[3]
    _write_json(gathered / "inventory.json", inventory)
    _write_json(gathered / "chrome/fallback-1.json", _fallback("A", ["TimesNewRomanPSMT"]))
    numbers = _numbers("Tahoma", "Tahoma", "กฃ", 600) | {"revision": 2.0, "marks": [[0x0E03, 0x0E03]]}
    _write_json(gathered / "faces/tahoma-0.json", numbers)

    write(gathered, tmp_path / "new", chromium)
    _write_json(tmp_path / "new/families.json", {})

    assert list(changes(tmp_path / "old", tmp_path / "old")) == []
    assert list(changes(tmp_path / "old", tmp_path / "new")) == [
        "symbol.ttf: gone",
        "tahoma.ttf: another file of +5 bytes",
        "symbol-0: gone",
        "tahoma-0: marks [] -> [3587]",
        "tahoma-0: revision 1.5 -> 2.0",
        "tahoma-0: characters: 1 new, 1 gone, 1 wider or narrower",
        "families.json: changed",
        "fallback.json: changed",
    ]

    (tmp_path / "old/families.json").unlink()
    assert list(changes(tmp_path / "old", tmp_path / "new"))[-2:] == ["families.json: new", "fallback.json: changed"]
    assert "families.json: gone" in changes(tmp_path / "new", tmp_path / "old")
