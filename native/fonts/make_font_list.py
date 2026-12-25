#!/usr/bin/env python3
"""Writes the list of Windows' font files that the library knows a caller's copy by: windows_font_files.h's.

It takes each file's SHA-256, size and number of faces from the lists that tools/fonts keeps beside the fonts' numbers.
A file that two Windows versions share is there once.

GN runs this script with the build's own Python. See docs/building.md.
"""

import argparse
import json
from collections.abc import Iterable
from pathlib import Path

SOURCE = """\
// Written by make_font_list.py.

#include "mitto/fonts/windows_font_files.h"

namespace mitto::fonts {{

namespace {{

constexpr auto kFiles = std::to_array<WindowsFontFile>({{
{files}
}});

}}  // namespace

base::span<const WindowsFontFile> GetWindowsFontFiles() {{
  return kFiles;
}}

}}  // namespace mitto::fonts
"""


def font_files(lists: Iterable[Path]) -> list[tuple[str, int, int]]:
    """The SHA-256, the size and the number of faces of each file, by the SHA-256.

    The faces are counted up to the last that a Machine claims, whose index in the file its key ends with."""
    files: dict[str, tuple[int, int]] = {}
    for path in lists:
        for entry in json.loads(path.read_text(encoding="utf-8"))["files"]:
            faces = 1 + max(int(key.rpartition("-")[2]) for key in entry["faces"])
            size, others = files.get(entry["sha256"], (entry["size"], 0))
            if size != entry["size"]:
                raise ValueError(f"{path} gives {entry['file']} another size than the list before it")
            files[entry["sha256"]] = (size, max(faces, others))
    return [(sha256, *numbers) for sha256, numbers in sorted(files.items())]


def source_of(files: Iterable[tuple[str, int, int]]) -> str:
    """The C++ source with the list."""
    rows: list[str] = []
    for sha256, size, faces in files:
        digest = ", ".join(f"0x{byte:02x}" for byte in bytes.fromhex(sha256))
        rows.append(f"    {{.sha256 = {{{digest}}}, .size = {size}, .faces = {faces}}},")
    return SOURCE.format(files="\n".join(rows))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, help="the C++ source to write")
    parser.add_argument("lists", type=Path, nargs="+", help="the list of a Windows version's files")
    arguments = parser.parse_args()
    arguments.output.write_text(source_of(font_files(arguments.lists)), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
