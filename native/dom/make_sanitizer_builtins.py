#!/usr/bin/env python3
# Copyright 2024 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""Writes the Sanitizer API's built-in configurations as C++ tables.

They come from Blink's copies of them, kept here as Blink has them:
sanitizer_builtins_default.json, the safe default that setHTML() and
new Sanitizer() take, and sanitizer_builtins_baseline.json, what
removeUnsafe() removes. The C++ holds the same names, in the files' order,
which sanitizer_builtins.cc puts into sets. A file whose shape differs from
what that code builds, such as a new key in a new Engine Release, stops the
build, as Blink's builtins_generate_config.py stops on a name it does not know.

GN runs this script with the build's own Python.
"""

# Upstream: third_party/blink/renderer/core/sanitizer/builtins_default_config.json
# Upstream: third_party/blink/renderer/core/sanitizer/builtins_baseline_config.json
# Upstream: third_party/blink/renderer/core/sanitizer/builtins_generate_config.py

import argparse
import json
import sys
from pathlib import Path
from typing import Any

XHTML = "http://www.w3.org/1999/xhtml"

HEADER = """\
// Written by make_sanitizer_builtins.py from sanitizer_builtins_default.json
// and sanitizer_builtins_baseline.json.

#ifndef MITTO_DOM_SANITIZER_BUILTIN_TABLES_H_
#define MITTO_DOM_SANITIZER_BUILTIN_TABLES_H_

#include <string_view>

#include "base/containers/span.h"

namespace mitto::sanitizer_builtin_tables {

// A name in a namespace, empty for none.
struct Name {
  std::u16string_view local_name;
  std::u16string_view namespace_uri;
};

// An element of the default's elements and its attributes.
struct Element {
  Name name;
  base::span<const Name> attributes;
};

"""

FOOTER = """\
}  // namespace mitto::sanitizer_builtin_tables

#endif  // MITTO_DOM_SANITIZER_BUILTIN_TABLES_H_
"""


class ShapeError(Exception):
    """A configuration whose shape the C++ does not build."""


def _check_keys(where: str, item: dict[str, Any], keys: set[str]) -> None:
    if set(item) != keys:
        raise ShapeError(f"{where}: keys {sorted(item)}, expected {sorted(keys)}")


def _name(where: str, item: Any, default_namespace: str | None) -> tuple[str, str]:
    """A name as Blink's script reads it: a string in the default namespace, or a dictionary."""
    if isinstance(item, str):
        return item, default_namespace or ""
    if not isinstance(item, dict):
        raise ShapeError(f"{where}: {item!r} is neither a string nor a dictionary")
    entry: dict[str, Any] = item  # pyright: ignore[reportUnknownVariableType]
    _check_keys(where, entry, {"name", "namespace"})
    name, namespace = entry["name"], entry["namespace"]
    if not isinstance(name, str) or not (namespace is None or isinstance(namespace, str)):
        raise ShapeError(f"{where}: {entry!r} has a name or namespace that is not a string")
    return name, namespace or ""


def _literal(text: str) -> str:
    if not text.isascii() or '"' in text or "\\" in text:
        raise ShapeError(f"{text!r} is not a plain name")
    return f'u"{text}"'


def _names_table(table: str, names: list[tuple[str, str]]) -> list[str]:
    if not names:
        raise ShapeError(f"{table} would have no items")
    lines = [f"inline constexpr Name {table}[] = {{"]
    lines += [f"    {{{_literal(local)}, {_literal(namespace)}}}," for local, namespace in names]
    return [*lines, "};", ""]


def write_tables(default: dict[str, Any], baseline: dict[str, Any]) -> str:
    """The header, from the two configurations."""
    _check_keys("default", default, {"elements", "processingInstructions", "attributes", "comments", "dataAttributes"})
    _check_keys("baseline", baseline, {"removeElements", "removeAttributes", "removeProcessingInstructions"})
    if default["processingInstructions"] or baseline["removeProcessingInstructions"]:
        raise ShapeError("processing instructions in a built-in configuration")
    if not isinstance(default["comments"], bool) or not isinstance(default["dataAttributes"], bool):
        raise ShapeError("default: comments and dataAttributes must be booleans")

    lines: list[str] = []
    elements: list[tuple[tuple[str, str], str]] = []
    for index, element in enumerate(default["elements"]):
        where = f"default elements[{index}]"
        _check_keys(where, element, {"name", "namespace", "attributes"})
        name = _name(where, {"name": element["name"], "namespace": element["namespace"]}, XHTML)
        attributes = [_name(f"{where}.attributes", item, None) for item in element["attributes"]]
        # An empty list is an empty span, as C++ has no array of no items.
        table = "{}"
        if attributes:
            table = f"kDefaultElementAttributes{index}"
            lines += _names_table(table, attributes)
        elements.append((name, table))
    lines.append("inline constexpr Element kDefaultElements[] = {")
    lines += [
        f"    {{{{{_literal(local)}, {_literal(namespace)}}}, {table}}}," for (local, namespace), table in elements
    ]
    lines += ["};", ""]
    lines += _names_table(
        "kDefaultAttributes", [_name("default attributes", item, None) for item in default["attributes"]]
    )
    lines.append(f"inline constexpr bool kDefaultComments = {'true' if default['comments'] else 'false'};")
    lines.append(f"inline constexpr bool kDefaultDataAttributes = {'true' if default['dataAttributes'] else 'false'};")
    lines.append("")
    lines += _names_table(
        "kBaselineRemoveElements",
        [_name("baseline removeElements", item, XHTML) for item in baseline["removeElements"]],
    )
    lines += _names_table(
        "kBaselineRemoveAttributes",
        [_name("baseline removeAttributes", item, None) for item in baseline["removeAttributes"]],
    )
    return HEADER + "\n".join(lines) + FOOTER


def main() -> int:
    parser = argparse.ArgumentParser(description="Writes the Sanitizer API's built-in configurations as C++ tables.")
    parser.add_argument("default", type=Path)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        text = write_tables(
            json.loads(args.default.read_text(encoding="utf-8")),
            json.loads(args.baseline.read_text(encoding="utf-8")),
        )
    except ShapeError as error:
        print(f"make_sanitizer_builtins.py: {error}", file=sys.stderr)
        return 1
    args.output.write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
