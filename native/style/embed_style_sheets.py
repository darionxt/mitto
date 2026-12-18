#!/usr/bin/env python3
"""Writes Chrome's user agent style sheets into a C++ file, so that the Page program holds their texts.

The sheets are Blink's own files in the source export. Each gets a constant named after its file, such as
kScrollButtonSheet for scroll_button.css, which default_style_sheet_texts.h declares. The icons that a sheet names go
into it as data: URLs, as grit puts them there when Chrome is built.

GN runs this script with the build's own Python. See docs/runtime.md.
"""

import argparse
import base64
import re
import sys
from collections.abc import Mapping, Sequence
from pathlib import Path

# The end of a C++ raw string here, which no sheet has.
DELIMITER = ')css"'

_URL = re.compile(r"""url\(\s*["']?(?!data:|http:|["'])([^"')\s]+)["']?\s*\)""")


class StyleSheetError(Exception):
    """Says what a sheet has that this script does not expect."""


def constant_name(file_name: str) -> str:
    """Returns the name of the constant that holds the sheet of a file."""
    words = re.split(r"[-_]", file_name.removesuffix(".css"))
    return f"k{''.join(word.capitalize() for word in words)}Sheet"


def with_icons(text: str, icons: Mapping[str, bytes]) -> str:
    """Returns a sheet with each icon that it names by a path in a data: URL.

    Raises:
        StyleSheetError: If `icons` does not hold one, by its name without directories.
    """

    def data_url(match: re.Match[str]) -> str:
        name = match[1].rpartition("/")[2]
        if not name.endswith(".svg") or name not in icons:
            raise StyleSheetError(f"it names {match[1]}, which is not one of the icons given with --icons")
        return f"url(data:image/svg+xml;base64,{base64.b64encode(icons[name]).decode()})"

    return _URL.sub(data_url, text)


def definition(file_name: str, text: str) -> str:
    """Returns the C++ that defines the constant of a sheet.

    Raises:
        StyleSheetError: If the text is not ASCII or does not fit into a raw string.
    """
    if not text.isascii() or DELIMITER in text:
        raise StyleSheetError(f"it is not ASCII, or has {DELIMITER}")
    return f'const char {constant_name(file_name)}[] = R"css({text}{DELIMITER};'


def main(arguments: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--header", required=True, help="the header that declares the constants, as C++ includes it")
    parser.add_argument("--output", type=Path, required=True, help="the C++ file to write")
    parser.add_argument("--icons", type=Path, nargs="*", default=[], help="the files that the sheets name")
    parser.add_argument("sheets", type=Path, nargs="+", help="the sheets")
    parsed = parser.parse_args(arguments)
    icons = {path.name: path.read_bytes() for path in parsed.icons}
    lines = ["// Written by embed_style_sheets.py.", "", f'#include "{parsed.header}"', "", "namespace mitto {", ""]
    for path in parsed.sheets:
        try:
            lines += [definition(path.name, with_icons(path.read_text(encoding="utf-8"), icons)), ""]
        except StyleSheetError as error:
            print(f"embed_style_sheets.py: {path}: {error}", file=sys.stderr)
            return 1
    lines += ["}  // namespace mitto", ""]
    parsed.output.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
