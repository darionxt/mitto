"""Tests of the test font of our own, which native/test/fonts_test.cc shapes text with as with a caller's font file."""

import hashlib
import json
from pathlib import Path

import pytest

from native.fonts import make_font_data

SAMPLE = Path(__file__).parents[2] / "native/test/sample_font"


def test_the_numbers_are_of_the_file() -> None:
    (entry,) = json.loads((SAMPLE / "list.json").read_text(encoding="utf-8"))["files"]
    file = (SAMPLE / entry["file"]).read_bytes()

    assert (entry["size"], entry["sha256"]) == (len(file), hashlib.sha256(file).hexdigest())


def test_the_tool_writes_what_the_repository_has(tmp_path: Path) -> None:
    pytest.importorskip("fontTools", reason="the tool makes the font with fontTools, which the fonts group installs")
    from tools.fonts.sample import write_sample

    write_sample(tmp_path)

    written = {path.relative_to(tmp_path) for path in tmp_path.rglob("*") if path.is_file()}
    assert written == {path.relative_to(SAMPLE) for path in SAMPLE.rglob("*") if path.is_file()}
    for path in written:
        # Git may give a text file the line endings of Windows there.
        assert (tmp_path / path).read_bytes().splitlines() == (SAMPLE / path).read_bytes().splitlines(), path


def test_a_face_is_found_by_its_index_in_the_file() -> None:
    """A collection can have a face that the Machine doesn't claim, and the ones after it keep their index."""
    data = make_font_data.Data(SAMPLE)

    faces = make_font_data.faces_of_file(data, ["sample-2", "sample-0"])

    assert faces == [data.place["sample-0"], make_font_data.NONE, data.place["sample-2"]]
