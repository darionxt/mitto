#!/usr/bin/env python3
"""Writes the Runtime's tables of CSS properties and values from Blink's CSS data. docs/runtime.md says how.

GN runs this with the build's own Python and the tree's source root, from which it imports Blink's model of the CSS
properties, build/scripts/core/css/css_properties.py, as Blink's own generators import it, with pyjson5, which reads
the json5 files, and jinja2, which one of Blink's scripts imports. The generator itself is the package next to this
file.
"""

import sys
from pathlib import Path

_SOURCE_ROOT_FLAG = "--source-root="


def import_paths(source_root: Path) -> tuple[list[str], list[str]]:
    """The directories to import the generator and Blink's scripts from, in a tree whose root is `source_root`.

    Returns:
        The directories that go before the standard library, and those that go after it: the tree's third_party,
        where jinja2 and markupsafe are, holds other directories too, which must not hide a module of the standard
        library.
    """
    first = [
        str(Path(__file__).resolve().parent),
        str(source_root / "third_party/blink/renderer/build/scripts"),
        str(source_root / "third_party/pyjson5/src"),
    ]
    return first, [str(source_root / "third_party")]


def run() -> int:
    arguments = sys.argv[1:]
    roots = [argument for argument in arguments if argument.startswith(_SOURCE_ROOT_FLAG)]
    if len(roots) != 1:
        print(f"usage: generate_style.py {_SOURCE_ROOT_FLAG}DIR ...", file=sys.stderr)
        return 2
    first, last = import_paths(Path(roots[0].removeprefix(_SOURCE_ROOT_FLAG)))
    sys.path[:0] = first
    sys.path += last
    arguments.remove(roots[0])

    from style_generator import main

    return main.main(arguments)


if __name__ == "__main__":
    sys.exit(run())
