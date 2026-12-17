#!/usr/bin/env python3
"""Writes the table of Blink's runtime-enabled features, with those that are on for stable on Windows.

GN runs this with the build's own Python and the tree's source root, from which it imports pyjson5 to read
runtime_enabled_features.json5. bindings_generator/runtime_features.py says which features are on.
"""

import argparse
import sys
from pathlib import Path


def run() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, required=True, help="the root of Chromium's tree")
    parser.add_argument("--runtime-enabled-features", type=Path, required=True, help="runtime_enabled_features.json5")
    parser.add_argument("--output-dir", type=Path, required=True, help="where the C++ goes")
    arguments = parser.parse_args()
    sys.path[:0] = [str(Path(__file__).resolve().parent), str(arguments.source_root / "third_party/pyjson5/src")]

    import json5  # pyright: ignore[reportMissingImports]
    from bindings_generator.errors import UnhandledError
    from bindings_generator.runtime_features import read_features, write_features

    with arguments.runtime_enabled_features.open(encoding="utf-8") as file:
        data = json5.load(file)  # pyright: ignore[reportUnknownMemberType, reportUnknownVariableType]
    try:
        files = write_features(read_features(data["data"]))  # pyright: ignore[reportUnknownArgumentType]
    except UnhandledError as error:
        print(f"generate_runtime_features.py: {error}", file=sys.stderr)
        return 1
    for name, content in files.items():
        path: Path = arguments.output_dir / name
        # As GN's actions restat, what includes an unchanged file does not compile again.
        if not path.is_file() or path.read_text(encoding="utf-8") != content:
            path.write_text(content, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(run())
