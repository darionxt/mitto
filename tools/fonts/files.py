"""Files that a run of `collect` leaves for a later one to go on from."""

import json
from pathlib import Path

__all__ = ["unfinished", "write_json"]


def unfinished(path: Path) -> Path:
    """Where `write_json` writes before the file is whole."""
    return path.with_name(f"{path.name}.unfinished")


def write_json(path: Path, value: object) -> None:
    """Writes `value` as JSON, whole or not at all, so that a file of that name is never one that a run left half done."""
    partial = unfinished(path)
    partial.write_text(json.dumps(value, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    partial.replace(path)
