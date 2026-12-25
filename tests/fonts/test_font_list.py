"""Tests of the list of Windows' font files that the library knows a caller's copy by."""

import json
import re
from pathlib import Path
from typing import Any

import pytest

from native.fonts import make_font_list

DATA = Path(__file__).parents[2] / "native/fonts/data"
LISTS = sorted(DATA.glob("*/list.json"))


def _entry(file: str, digit: str, size: int, *faces: int) -> dict[str, Any]:
    return {"file": file, "size": size, "sha256": digit * 64, "faces": [f"{Path(file).stem}-{face}" for face in faces]}


def _write(path: Path, *entries: dict[str, Any]) -> Path:
    path.write_text(json.dumps({"files": entries}), encoding="utf-8")
    return path


def test_every_file_and_face_of_each_version_is_listed() -> None:
    files = {sha256: (size, faces) for sha256, size, faces in make_font_list.font_files(LISTS)}
    assert len(LISTS) == 2
    for path in LISTS:
        for entry in json.loads(path.read_text(encoding="utf-8"))["files"]:
            size, faces = files[entry["sha256"]]
            assert size == entry["size"]
            assert all(int(face.rpartition("-")[2]) < faces for face in entry["faces"])


def test_no_two_files_are_of_one_size() -> None:
    # The Session reads and hashes a file only where its size is that of the one it looks for, so it reads one at most.
    sizes = [size for _, size, _ in make_font_list.font_files(LISTS)]

    assert len(set(sizes)) == len(sizes)


def test_a_file_of_two_versions_is_listed_once_with_the_faces_of_both(tmp_path: Path) -> None:
    first = _write(tmp_path / "10.json", _entry("b.ttc", "b", 20, 0), _entry("a.ttf", "a", 10, 0))
    second = _write(tmp_path / "11.json", _entry("b.ttc", "b", 20, 0, 2))

    assert make_font_list.font_files([first, second]) == [("a" * 64, 10, 1), ("b" * 64, 20, 3)]


def test_a_file_of_two_sizes_is_refused(tmp_path: Path) -> None:
    first = _write(tmp_path / "10.json", _entry("a.ttf", "a", 10, 0))
    second = _write(tmp_path / "11.json", _entry("a.ttf", "a", 11, 0))

    with pytest.raises(ValueError, match="another size"):
        make_font_list.font_files([first, second])


def test_the_source_has_a_row_for_each_file_in_the_order_of_their_hashes() -> None:
    # The library looks a file up by a binary search.
    files = make_font_list.font_files(LISTS)
    rows = re.findall(r"\{\.sha256 = \{(.*?)\}, \.size = (\d+), \.faces = (\d+)\}", make_font_list.source_of(files))

    listed = [
        (bytes(int(byte, 16) for byte in digest.split(", ")).hex(), int(size), int(faces))
        for digest, size, faces in rows
    ]
    assert listed == files == sorted(files)
