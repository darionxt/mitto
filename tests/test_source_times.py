"""The times that CI gives the files of native/ over a build directory from a cache."""

import os
from pathlib import Path

import pytest

from tools.source_times import record, restore

_BUILT = 1_700_000_000_000_000_000
_CHECKED_OUT = _BUILT + 3_600_000_000_000


def _checkout(sources: Path, files: dict[str, str], time: int) -> None:
    for name, text in files.items():
        path = sources / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        os.utime(path, ns=(time, time))


def test_only_a_file_that_still_holds_what_was_built_gets_the_time_of_the_build(tmp_path: Path) -> None:
    built, checked_out, build_dir = tmp_path / "built", tmp_path / "checked_out", tmp_path / "out"
    build_dir.mkdir()
    _checkout(built, {"BUILD.gn": "a", "dom/node.cc": "b", "dom/gone.cc": "c"}, _BUILT)
    record(build_dir, built)
    _checkout(checked_out, {"BUILD.gn": "a", "dom/node.cc": "changed", "dom/new.cc": "c"}, _CHECKED_OUT)

    assert restore(build_dir, checked_out) == (1, 3)

    assert (checked_out / "BUILD.gn").stat().st_mtime_ns == _BUILT
    assert (checked_out / "dom/node.cc").stat().st_mtime_ns >= _CHECKED_OUT
    assert (checked_out / "dom/new.cc").stat().st_mtime_ns >= _CHECKED_OUT


@pytest.mark.parametrize("recorded", [True, False])
def test_a_file_that_another_build_directory_made_old_is_new_to_one_that_was_built_without_it(
    recorded: bool, tmp_path: Path
) -> None:
    """The library's directory and the Runtime's can come from different builds. Had the file kept the time of the first,
    the second would skip what it has to build again."""
    sources, library, runtime = tmp_path / "native", tmp_path / "library", tmp_path / "runtime"
    library.mkdir()
    runtime.mkdir()
    _checkout(sources, {"dom/node.cc": "a"}, _BUILT)
    record(library, sources)
    if recorded:
        _checkout(sources, {"dom/node.cc": "b"}, _BUILT)
        record(runtime, sources)
        _checkout(sources, {"dom/node.cc": "a"}, _CHECKED_OUT)

    restore(library, sources)
    assert (sources / "dom/node.cc").stat().st_mtime_ns == _BUILT
    assert restore(runtime, sources) == (0, 1)

    assert (sources / "dom/node.cc").stat().st_mtime_ns > _CHECKED_OUT
