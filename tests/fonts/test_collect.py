"""Tests of how a run of tools/fonts' collection goes on in the folder of an earlier one."""

import json
from dataclasses import replace
from pathlib import Path
from typing import cast

import pytest

pytest.importorskip("fontTools")

from tools.fonts.cases import ORIENTATIONS, TEXTS
from tools.fonts.chrome import DevTools
from tools.fonts.collect import (
    SECTIONS,
    Machine,
    Options,
    check,
    check_inputs,
    chrome_sections,
    collect,
    vertical,
)
from tools.fonts.files import unfinished, write_json


@pytest.fixture
def options(tmp_path: Path) -> Options:
    fonts, out = tmp_path / "fonts", tmp_path / "out"
    fonts.mkdir()
    out.mkdir()
    (fonts / "mitto.ttf").write_bytes(b"a font")
    (tmp_path / "chrome.exe").write_bytes(b"Chrome")
    return Options(out=out, folders=[fonts], chrome=tmp_path / "chrome.exe", emoji_test=None)


def test_a_run_from_the_same_machine_goes_on(options: Options) -> None:
    check_inputs(options)
    (options.out / "system.json").write_text("{}", encoding="utf-8")

    check_inputs(options)


def test_a_run_can_add_the_sections_of_chrome(options: Options) -> None:
    check_inputs(replace(options, chrome=None))
    check_inputs(options)

    assert json.loads((options.out / "inputs.json").read_text(encoding="utf-8"))["chrome"]["seed"] is False


def test_numbers_of_another_chrome_or_another_font_are_not_mixed(options: Options) -> None:
    check_inputs(options)

    with pytest.raises(ValueError, match="another chrome"):
        check_inputs(replace(options, switches=("--lang=en-US",)))
    (options.folders[0] / "mitto.ttf").write_bytes(b"a newer font")
    with pytest.raises(ValueError, match="another fonts"):
        check_inputs(replace(options, chrome=None))


def test_a_folder_that_another_program_filled_is_refused(options: Options) -> None:
    (options.out / "inventory.json").write_text("[]", encoding="utf-8")

    with pytest.raises(ValueError, match="not empty"):
        check_inputs(options)


def test_a_list_of_emoji_that_the_run_cannot_use_leaves_no_trace(options: Options, tmp_path: Path) -> None:
    emoji_test = tmp_path / "emoji-test.txt"
    emoji_test.write_text("# Version: 5.0\n", encoding="utf-8")

    with pytest.raises(ValueError, match="list of emoji"):
        check_inputs(replace(options, emoji_test=emoji_test))

    assert list(options.out.iterdir()) == []


def test_a_run_goes_on_from_one_that_stopped_before_its_inputs_were_whole(options: Options) -> None:
    unfinished(options.out / "inputs.json").write_text('{"win', encoding="utf-8")

    check_inputs(options)

    assert [path.name for path in options.out.iterdir()] == ["inputs.json"]


def test_a_section_that_could_not_be_written_is_not_taken_for_one(tmp_path: Path) -> None:
    with pytest.raises(TypeError):
        write_json(tmp_path / "gdi.json", {"a": object()})
    assert not (tmp_path / "gdi.json").exists()

    write_json(tmp_path / "gdi.json", {"a": 1})

    assert [path.name for path in tmp_path.iterdir()] == ["gdi.json"]
    assert json.loads((tmp_path / "gdi.json").read_text(encoding="utf-8")) == {"a": 1}


def test_a_section_runs_alone(options: Options) -> None:
    collect(replace(options, sections=frozenset({"system"})))

    assert {path.name for path in options.out.iterdir()} == {"inputs.json", "system.json"}


def test_a_section_of_no_such_name_is_refused_before_anything_is_written(options: Options) -> None:
    with pytest.raises(ValueError, match="no section is named fallbacks"):
        collect(replace(options, sections=frozenset({"system", "fallbacks"})))

    assert list(options.out.iterdir()) == []


def test_chrome_measures_the_sections_that_are_asked_for(options: Options, tmp_path: Path) -> None:
    emoji_test = tmp_path / "emoji-test.txt"
    emoji_test.write_text("# Version: 17.0\n", encoding="utf-8")
    options = replace(options, emoji_test=emoji_test)
    machine = Machine({})

    every = chrome_sections(options, machine, 1)

    assert {name.removesuffix("-1") for name in every} | {
        "system",
        "inventory",
        "gdi",
        "families",
        "chrome",
    } == SECTIONS
    assert chrome_sections(replace(options, sections=frozenset({"chrome"})), machine, 1).keys() == every.keys()
    asked = replace(options, sections=frozenset({"matching", "fallback"}))
    assert chrome_sections(asked, machine, 1).keys() == {"matching-1", "fallback-1"}
    assert chrome_sections(asked, machine, 2) == {}


def test_vertical_lines_are_measured_with_the_runs_of_horizontal_ones(monkeypatch: pytest.MonkeyPatch) -> None:
    fonts: list[dict[str, object]] = []

    def lengths(page: object, runs: list[tuple[dict[str, object], str]]) -> list[float]:
        fonts.extend(font for font, _ in runs)
        return [float(len(text)) for _, text in runs]

    monkeypatch.setattr("tools.fonts.chrome.widths_of", lengths)
    monkeypatch.setattr("tools.fonts.chrome.heights_of", lengths)
    page = cast(DevTools, None)

    widths = check(page, [None, "Arial"], 1.25)["runs"]
    of_widths = [dict(font) for font in fonts]
    fonts.clear()
    heights = vertical(page, [None, "Arial"], 1.25)["runs"]

    for orientation in ORIENTATIONS:
        assert [[*run[:5], *run[6:]] for run in heights if run[5] == orientation] == widths
        assert [
            {name: value for name, value in font.items() if name != "orientation"}
            for font in fonts
            if font["orientation"] == orientation
        ] == of_widths
    sideways = [run for run in heights if run[5] == "sideways"]
    assert [run[:2] + run[6:7] for run in sideways] == [[f, 16.0, text] for f in range(2) for text in range(len(TEXTS))]
    assert len(heights) == 2 * len(widths) + len(sideways)


def test_names_in_other_languages_are_asked_for_once() -> None:
    names = {"1": [[1033, "Mitto"], [1041, "ミット"], [1042, "미토"]], "16": [[1041, "ミット"]]}
    machine = Machine({"b-0": {"names": names}, "a-0": {"names": {"1": [[1033, "Mitto Two"], [1041, "Mitto"]]}}})

    assert machine.other_names(1, 16) == {"ミット": "b-0", "미토": "b-0"}
