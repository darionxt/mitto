"""The generator's command line, which native/css/BUILD.gn runs."""

import argparse
import shlex
import sys
from pathlib import Path
from typing import Protocol

from style_generator import (
    computed_style_keyword_writer,
    computed_style_writer,
    computed_value_writer,
    keyword_writer,
    listing,
    parse_writer,
    property_equality_writer,
    property_writer,
    shorthand_writer,
    style_builder_writer,
    typed_om_writer,
)
from style_generator.errors import UnhandledError
from style_generator.model import DataFiles, StyleModel, read_model

__all__ = ["WRITERS", "Writer", "main", "write_files"]


class Writer(Protocol):
    """A module that writes some of the generator's files: OUTPUTS names them, and write() gives each one's text."""

    OUTPUTS: tuple[str, ...]

    def write(self, model: StyleModel) -> dict[str, str]: ...


# Each writer of the generator, in no particular order: their files must not overlap.
WRITERS: tuple[Writer, ...] = (
    listing,
    property_writer,
    keyword_writer,
    shorthand_writer,
    parse_writer,
    computed_style_writer,
    computed_style_keyword_writer,
    style_builder_writer,
    computed_value_writer,
    property_equality_writer,
    typed_om_writer,
)


class _Parser(argparse.ArgumentParser):
    """A parser that reads a response file as GN writes it: on one line, quoted as a Unix shell quotes."""

    def convert_arg_line_to_args(self, arg_line: str) -> list[str]:
        return shlex.split(arg_line)


def _parse(argv: list[str]) -> argparse.Namespace:
    parser = _Parser(description=__doc__, fromfile_prefix_chars="@")
    for field in DataFiles.__dataclass_fields__:
        parser.add_argument(f"--{field.replace('_', '-')}", type=Path, required=True, help=f"{field}.json5")
    parser.add_argument(
        "--unparsed-property",
        action="append",
        default=[],
        help="a property of native/css/properties.gni, for which the Runtime has no parser",
    )
    parser.add_argument("--output-dir", type=Path, required=True, help="where the files go")
    parser.add_argument("--output", action="append", default=[], help="a file that GN expects in the output directory")
    return parser.parse_args(argv)


def write_files(model: StyleModel, writers: tuple[Writer, ...] = WRITERS) -> dict[str, str]:
    """The text of every file of the writers, by name.

    Raises:
        UnhandledError: if a writer writes other files than its OUTPUTS, or two writers the same file.
    """
    files: dict[str, str] = {}
    for writer in writers:
        written = writer.write(model)
        if set(written) != set(writer.OUTPUTS):
            raise UnhandledError(f"a writer says it writes {sorted(writer.OUTPUTS)} and writes {sorted(written)}")
        if overlap := set(files) & set(written):
            raise UnhandledError(f"two writers write {', '.join(sorted(overlap))}")
        files.update(written)
    return files


def main(argv: list[str]) -> int:
    """Reads Blink's CSS data and writes every file of the writers into the output directory.

    Args:
        argv: the command line, without the program.
    """
    arguments = _parse(argv)
    try:
        model = read_model(
            DataFiles(**{field: getattr(arguments, field) for field in DataFiles.__dataclass_fields__}),
            unparsed_properties=tuple(arguments.unparsed_property),
        )
        files = write_files(model)
    except UnhandledError as error:
        print(f"generate_style.py: {error}", file=sys.stderr)
        return 1
    expected = set(arguments.output)
    if expected != set(files):
        print(
            f"generate_style.py: GN expects {sorted(expected - set(files))} and the generator writes "
            f"{sorted(set(files) - expected)} besides; update native/css/BUILD.gn",
            file=sys.stderr,
        )
        return 1
    for name, content in files.items():
        _write_if_changed(arguments.output_dir / name, content)
    return 0


def _write_if_changed(path: Path, content: str) -> None:
    """Writes the file only if its content changes, so that ninja, which GN's actions restat, compiles again only what
    a change of the data or of the generator changes."""
    if path.is_file() and path.read_text(encoding="utf-8") == content:
        return
    path.write_text(content, encoding="utf-8")
