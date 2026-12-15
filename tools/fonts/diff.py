"""What changed between two folders that `write` made, such as before and after an update of Windows, face by face."""

import json
from collections.abc import Iterator, Mapping
from pathlib import Path
from typing import Any

from tools.fonts.compact import unfold_advances

__all__ = ["changes"]

# A change of a face's list up to this length is shown as it is.
_SHORT = 100


def changes(old: Path, new: Path) -> Iterator[str]:
    """A line for each file, face and list that differs."""
    old_list, new_list = _read(old / "list.json"), _read(new / "list.json")
    for name in ("windows", "chrome"):
        if old_list[name] != new_list[name]:
            yield f"{name}: {_plain(old_list[name])} -> {_plain(new_list[name])}"
    old_files, new_files = _files(old_list), _files(new_list)
    for name in sorted(old_files.keys() | new_files.keys()):
        if name not in new_files or name not in old_files:
            yield f"{name}: {'new' if name in new_files else 'gone'}"
        elif old_files[name]["sha256"] != new_files[name]["sha256"]:
            yield f"{name}: another file of {new_files[name]['size'] - old_files[name]['size']:+d} bytes"
    old_faces, new_faces = _documents(old / "faces"), _documents(new / "faces")
    for key in sorted(old_faces.keys() | new_faces.keys()):
        if key not in new_faces or key not in old_faces:
            yield f"{key}: {'new' if key in new_faces else 'gone'}"
        else:
            yield from (f"{key}: {change}" for change in _face_changes(_read(old_faces[key]), _read(new_faces[key])))
    for name in ("families", "strikes", "emoji", "fallback"):
        before, after = _read_any(old / f"{name}.json"), _read_any(new / f"{name}.json")
        if before != after:
            yield f"{name}.json: {'new' if before is None else 'gone' if after is None else 'changed'}"


def _face_changes(old: Mapping[str, Any], new: Mapping[str, Any]) -> Iterator[str]:
    for name in sorted((old.keys() | new.keys()) - {"advances"}):
        if name not in old or name not in new:
            yield f"{name} {'new' if name in new else 'gone'}"
        elif old[name] != new[name]:
            line = f"{_plain(old[name])} -> {_plain(new[name])}"
            yield f"{name} {line if len(line) <= _SHORT else 'changed'}"
    before, after = unfold_advances(old["advances"]), unfold_advances(new["advances"])
    counts = {
        "new": len(after.keys() - before.keys()),
        "gone": len(before.keys() - after.keys()),
        "wider or narrower": sum(before[c] != after[c] for c in before.keys() & after.keys()),
    }
    if any(counts.values()):
        yield "characters: " + ", ".join(f"{count} {what}" for what, count in counts.items() if count)


def _plain(value: object) -> str:
    return value if isinstance(value, str) else json.dumps(value, ensure_ascii=False)


def _files(found: Mapping[str, Any]) -> dict[str, Any]:
    return {entry["file"]: entry for entry in found["files"]}


def _documents(folder: Path) -> dict[str, Path]:
    return {path.stem: path for path in folder.glob("*.json")}


def _read_any(path: Path) -> Any:
    """A file of a kind that an older or a newer version may lack, which is None then."""
    return _read(path) if path.exists() else None


def _read(path: Path) -> Any:
    return json.loads(path.read_text(encoding="utf-8"))
