"""Tests of the cases that native/test/fonts_test.cc checks the Page's fonts with, and of what makes them."""

import json
from pathlib import Path
from typing import Any

import pytest

from tools.fonts.cases import (
    CLAIMED_FAMILIES,
    GENERIC_FAMILIES,
    ORIENTATIONS,
    OTHER_FAMILIES,
    SIDEWAYS,
    TEXTS,
    WINDOWS_FAMILIES,
)
from tools.fonts.compact import characters
from tools.fonts.expected import CHECKED_TEXTS, faces_of, joined_of, left_out, settings_of, vertical_of, widths_of
from tools.fonts.write import Gathered

ROOT = Path(__file__).parents[2]
CASES = ROOT / "native/test/fonts"
VERSIONS = sorted(path.stem for path in CASES.glob("windows_*.json"))


def _read(path: Path) -> Any:
    return json.loads(path.read_text(encoding="utf-8"))


def _postscript_names(version: str) -> set[str]:
    faces = [_read(path) for path in (ROOT / "native/fonts/data" / version / "faces").iterdir()]
    return {face["names"]["postscript"] for face in faces if "names" in face}


@pytest.mark.parametrize("version", VERSIONS)
def test_the_cases_name_no_font_that_the_machine_does_not_claim(version: str) -> None:
    cases, claimed = _read(CASES / f"{version}.json"), _postscript_names(version)
    assert set(cases["faces"]["names"]) <= claimed
    assert {face for _, rows in cases["fallback"] for _, _, face in rows} <= claimed
    assert {row[-1] for rows in cases["names"].values() for row in rows} <= claimed
    families = set(cases["widths"]["families"])
    assert families >= {*GENERIC_FAMILIES, *OTHER_FAMILIES}
    # Besides them, a claimed family's faces have names of their own, such as "Yu Gothic Light".
    others = families - {*GENERIC_FAMILIES, *OTHER_FAMILIES, *WINDOWS_FAMILIES, *CLAIMED_FAMILIES[version]}
    assert all(any(name.startswith(f"{family} ") for family in CLAIMED_FAMILIES[version]) for name in others)


@pytest.mark.parametrize("version", VERSIONS)
def test_the_cases_say_which_windows_they_are_of(version: str) -> None:
    assert f"windows_{_read(CASES / f'{version}.json')['windows']}" == version


@pytest.mark.parametrize("version", VERSIONS)
def test_every_family_has_the_same_cases(version: str) -> None:
    widths = _read(CASES / f"{version}.json")["widths"]
    assert widths["texts"] == [TEXTS[text] for text in CHECKED_TEXTS]
    assert len(widths["widths"]) == len(widths["families"])
    assert {len(rows) for rows in widths["widths"]} == {len(CHECKED_TEXTS)}
    assert {len(row) for rows in widths["widths"] for row in rows} == {len(widths["cases"])}


@pytest.mark.parametrize("version", VERSIONS)
def test_vertical_lines_have_the_cases_of_the_widths_in_each_orientation(version: str) -> None:
    cases = _read(CASES / f"{version}.json")
    vertical, widths = cases["vertical"], cases["widths"]
    assert (vertical["families"], vertical["texts"]) == (widths["families"], widths["texts"])
    by_orientation = {
        orientation: [case[:-1] for case in vertical["cases"] if case[-1] == orientation]
        for orientation in (*ORIENTATIONS, SIDEWAYS[-1])
    }
    scales = dict.fromkeys(scale for scale, *_ in widths["cases"])
    sideways = [[scale, *SIDEWAYS[:-1]] for scale in scales]
    assert by_orientation == {**dict.fromkeys(ORIENTATIONS, widths["cases"]), SIDEWAYS[-1]: sideways}
    assert len(vertical["rows"]) == len(vertical["families"])
    assert set(vertical["rows"]) == set(range(len(vertical["heights"])))
    assert {len(rows) for rows in vertical["heights"]} == {len(CHECKED_TEXTS)}
    assert {len(row) for rows in vertical["heights"] for row in rows} == {len(vertical["cases"])}


@pytest.mark.parametrize("version", VERSIONS)
def test_the_fallback_agrees_with_the_data(version: str) -> None:
    (_, cases), *_ = _read(CASES / f"{version}.json")["fallback"]
    expected = {c: face for first, last, face in cases for c in characters([[first, last]])}
    for first, last, face in _read(ROOT / "native/fonts/data" / version / "fallback.json")["characters"]:
        assert {expected[c] for c in characters([[first, last]])} == {face}


def _measured(tmp_path: Path, scale: str, runs: list[list[object]]) -> Gathered:
    chrome = tmp_path / "chrome"
    chrome.mkdir(exist_ok=True)
    document = {"families": [None, "Arial"], "texts": list(TEXTS), "runs": runs}
    (chrome / f"check-{scale}.json").write_text(json.dumps(document), encoding="utf-8")
    return Gathered(tmp_path)


def _runs(sizes: list[float], family: int) -> list[list[object]]:
    return [[family, size, False, 400, "normal", text, size + family] for size in sizes for text in range(len(TEXTS))]


def test_the_widths_stand_by_family_text_and_case(tmp_path: Path) -> None:
    _measured(tmp_path, "1", [*_runs([9.0, 12.0], 0), *_runs([9.0, 12.0], 1)])
    out = widths_of(_measured(tmp_path, "1.5", [*_runs([9.0], 0), *_runs([9.0], 1)]), [1, 1.5])
    assert out["cases"] == [
        [1, 9.0, False, 400, "normal"],
        [1, 12.0, False, 400, "normal"],
        [1.5, 9.0, False, 400, "normal"],
    ]
    assert out["widths"] == [[[9 * 64, 12 * 64, 9 * 64]] * len(CHECKED_TEXTS), [[640, 832, 640]] * len(CHECKED_TEXTS)]


def test_the_heights_stand_by_orientation_too(tmp_path: Path) -> None:
    runs = [
        [family, size, False, 400, "normal", orientation, text, size + family % 2]
        for family in range(4)
        for text in range(len(TEXTS))
        for size, orientation in ((9.0, "upright"), (9.0, "mixed"), (16.0, "sideways"))
    ]
    document = {"families": [None, "Arial", "serif", "Tahoma"], "texts": list(TEXTS), "runs": runs}
    (tmp_path / "chrome").mkdir()
    (tmp_path / "chrome/vertical-1.json").write_text(json.dumps(document), encoding="utf-8")
    # "Tahoma" has no widths.
    (tmp_path / "chrome/check-1.json").write_text(json.dumps({"families": [None, "Arial", "serif"]}), encoding="utf-8")

    out = vertical_of(Gathered(tmp_path), [1])

    assert out["families"] == [None, "Arial", "serif"]
    assert out["cases"] == [
        [1, 9.0, False, 400, "normal", "upright"],
        [1, 9.0, False, 400, "normal", "mixed"],
        [1, 16.0, False, 400, "normal", "sideways"],
    ]
    assert out["heights"] == [[[9 * 64, 9 * 64, 16 * 64]] * len(CHECKED_TEXTS), [[640, 640, 1088]] * len(CHECKED_TEXTS)]
    assert out["rows"] == [0, 1, 0]


def test_a_family_with_widths_and_no_heights_is_refused(tmp_path: Path) -> None:
    (tmp_path / "chrome").mkdir()
    for section, families in (("vertical", [None]), ("check", [None, "Arial"])):
        runs = [[0, 9.0, False, 400, "normal", "upright", text, 9.0] for text in range(len(TEXTS))]
        document = {"families": families, "texts": list(TEXTS), "runs": runs}
        (tmp_path / f"chrome/{section}-1.json").write_text(json.dumps(document), encoding="utf-8")
    with pytest.raises(ValueError, match="no heights"):
        vertical_of(Gathered(tmp_path), [1])


def test_the_widths_that_are_no_cases_are_counted(tmp_path: Path) -> None:
    _measured(tmp_path, "1", [*_runs([9.0, 12.0], 0), *_runs([9.0, 12.0], 1)])
    assert left_out(tmp_path) == 4


def test_runs_out_of_order_are_refused(tmp_path: Path) -> None:
    with pytest.raises(ValueError, match="one order"):
        widths_of(_measured(tmp_path, "1", [*_runs([9.0, 12.0], 0), *_runs([12.0, 9.0], 1)]), [1])


def _face(postscript: str, family: str, *, symbols: str = "") -> dict[str, object]:
    return {
        "names": {"1": [[0x409, family]], "6": [[0x409, postscript]]},
        "symbol": bool(symbols),
        "advances": [[ord(c), [1000]] for c in symbols],
    }


def test_the_face_of_a_letter_that_the_family_lacks_is_no_case() -> None:
    drawn = [
        ("Arial", "ArialMT"),
        ("None", "TimesMT"),
        ("Letters", "LettersMT"),
        ("Signs", "TimesMT"),
        ("Made up", "Arial_A"),
    ]
    fonts = [[["", postscript, 1]] for _, postscript in drawn]
    used = {"cases": [[family, 400, "normal"] for family, _ in drawn], "fonts": fonts}
    matched = {
        "cases": [
            ["Arial", {"family": "Arial Thin", "size": 16.0, "weight": 400, "style": "normal"}],
            ["Arial", {"family": "Arial", "size": 16.0, "weight": 400, "style": "oblique 5deg", "stretch": 50.0}],
            ["Signs", {"family": "Signs Thin", "size": 16.0, "weight": 400, "style": "normal"}],
        ],
        "fonts": [fonts[0], fonts[1], fonts[0]],
    }
    faces = [
        _face("ArialMT", "Arial"),
        _face("TimesMT", "Times"),
        _face("LettersMT", "Letters", symbols="\uf048"),
        _face("SignsMT", "Signs", symbols="\uf061"),
    ]
    assert faces_of(used, matched, faces) == {
        "names": ["ArialMT", "LettersMT", "TimesMT"],
        "cases": [["", 400, "normal", 100], [" Thin", 400, "normal", 100], ["", 400, "oblique 5deg", 50.0]],
        "families": [family for family, _ in drawn],
        "faces": [[0, 0, 2], [2, None, None], [1, None, None], [None] * 3, [None] * 3],
    }


def test_the_widths_under_settings_stand_by_family_text_and_case() -> None:
    settings = [["letter-spacing", "1px"], ["font-kerning", "none"]]
    runs = [
        [family, text, setting, size, size + setting]
        for family in range(2)
        for text in range(len(TEXTS))
        for setting in range(2)
        for size in (16, 72)
    ]
    measured = {"families": [None, "Arial"], "texts": list(TEXTS), "settings": settings, "runs": runs}

    out = settings_of(measured, CHECKED_TEXTS)

    assert out["texts"] == [TEXTS[text] for text in CHECKED_TEXTS]
    assert out["cases"] == [[*setting, size] for setting in settings for size in (16, 72)]
    assert out["widths"] == [[[16 * 64, 72 * 64, 17 * 64, 73 * 64]] * len(CHECKED_TEXTS)] * 2
    assert settings_of(measured)["texts"] == list(TEXTS)


def test_a_face_has_no_width_of_a_letter_that_it_lacks() -> None:
    font = {"size": 2048, "style": "normal"}
    faces = {
        "a-0": {"font": {**font, "family": "A", "weight": 400}, "texts": ["\u0628"], "widths": [700]},
        "b-0": {"font": {**font, "family": "B", "weight": 700}, "texts": ["\u0628", "\u0750"], "widths": [800, 900]},
    }

    assert joined_of({"size": 2048, "faces": faces}) == {
        "size": 2048,
        "texts": ["\u0628", "\u0750"],
        "faces": [["A", 400, "normal", [700, None]], ["B", 700, "normal", [800, 900]]],
    }
