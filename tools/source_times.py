#!/usr/bin/env python3
"""Lets a build directory that CI restores from a cache know which files of native/ have changed since it was saved.

ninja builds a step again when one of its files is newer than what the step made. A checkout gives every file the time at
which it was written, so over a build directory from a cache every file of native/ is newer, and ninja would build all of
mitto's own code again, whatever a pull request changes. So a build leaves the content and the time of each file beside
what it made, and the next one gives a file that still has that content that time again:

    source_times.py restore <build directory>    after the cache is restored, before the build
    source_times.py record <build directory>     after the build, before the cache is saved

A file that has changed, or that is new, gets the time of now, which is later than anything in the build directory.
Leaving its time alone would not do: CI restores the library's and the Runtime's directories one after the other, and
each can be of another build, so a file can come with the time that the other directory gave it. What the export holds
needs none of this: its archive keeps the times. This file is not in tools/workspace,
whose content names the caches, and it needs only the standard library.
"""

import argparse
import hashlib
import json
import os
import sys
from collections.abc import Iterator
from pathlib import Path

NATIVE = Path(__file__).resolve().parents[1] / "native"
RECORD = "source_times.json"


def files_of(directory: Path) -> Iterator[tuple[str, Path]]:
    """Returns each file below a directory, with its path from there, which has `/` on every Host."""
    for root, _, names in os.walk(directory):
        for name in names:
            path = Path(root) / name
            yield path.relative_to(directory).as_posix(), path


def digest_of(path: Path) -> str:
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def record(build_dir: Path, sources: Path = NATIVE) -> int:
    """Writes down what each source file holds and its time. Returns how many there are."""
    seen = {name: [digest_of(path), path.stat().st_mtime_ns] for name, path in files_of(sources)}
    (build_dir / RECORD).write_text(json.dumps(seen, indent=0, sort_keys=True), encoding="utf-8")
    return len(seen)


def restore(build_dir: Path, sources: Path = NATIVE) -> tuple[int, int]:
    """Gives the source files that hold what they held at the last build the time that they had then, and the others the
    time of now, as it does all of them for a build directory without a record.

    Returns how many hold what they held, and how many files there are.
    """
    file = build_dir / RECORD
    seen: dict[str, tuple[str, int]] = json.loads(file.read_text(encoding="utf-8")) if file.is_file() else {}
    unchanged = total = 0
    for name, path in files_of(sources):
        total += 1
        digest, time = seen.get(name, ("", 0))
        if digest and digest_of(path) == digest:
            os.utime(path, ns=(time, time))
            unchanged += 1
        else:
            os.utime(path)
    return unchanged, total


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["restore", "record"])
    parser.add_argument("build_dir", type=Path, metavar="build-directory")
    arguments = parser.parse_args()
    if arguments.command == "record":
        print(f"recorded the times of {record(arguments.build_dir)} files of native/")
    else:
        unchanged, total = restore(arguments.build_dir)
        print(f"{unchanged} of {total} files of native/ are as they were at the last build in {arguments.build_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
