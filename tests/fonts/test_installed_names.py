"""Tests that native/test/fonts/installed_names_test.cc asks for the names, and expects the answers, of the Baseline."""

import json
import re
from pathlib import Path

import pytest

ROOT = Path(__file__).parents[2]
# What the Baseline's page asked: each name by itself, and beside a face of that name that had not loaded. By itself a
# name that no font has passes too.
CHECK = "document.fonts.check(): of each name, alone and with an unloaded FontFace of that name"


@pytest.mark.parametrize(("table", "installed"), [("kInstalled", True), ("kNotInstalled", False)])
def test_the_names_are_those_of_the_baseline(table: str, installed: bool) -> None:
    baseline = json.loads((ROOT / "tests/baselines/157/script/page.json").read_text(encoding="utf-8"))
    answers: dict[str, list[bool]] = baseline["values"][CHECK]["value"]
    source = (ROOT / "native/test/fonts/installed_names_test.cc").read_text(encoding="utf-8")
    found = re.search(rf"{table}\[\] = \{{(.*?)\}};", source, re.DOTALL)
    assert found is not None
    names = re.findall(r'u"([^"]*)"', found[1])
    assert names == [name for name, (_, beside_a_face) in answers.items() if beside_a_face is installed]
