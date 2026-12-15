# fontTools has no types; its objects are read here and turned into numbers at once.
# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
# pyright: reportOptionalSubscript=false
"""Every font file of the machine's font folders: its hash and its faces' numbers, one JSON file per face.

A variable face gets a file for each of its named instances too, made with fontTools' instancer from the face without
its outlines, so that the instance's advances, kerning and metrics come from HVAR, GDEF's variations and MVAR, as
DirectWrite and HarfBuzz take them.
"""

import json
import os
import sys
from collections import Counter
from collections.abc import Iterator, Mapping
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools.varLib.varStore import NO_VARIATION_INDEX

from tools.fonts import cases
from tools.fonts.faces import NameGuard, face_numbers, open_faces, sha256_of
from tools.fonts.files import write_json

FONT_SUFFIXES = (".ttf", ".ttc", ".otf", ".otc")

# The families that the Machine claims, by name ID 1 or 16: those that every installation of Windows 11 has. The faces
# of any other family are listed and not read.
CLAIMED_FAMILIES = frozenset(
    {
        *cases.WINDOWS_FAMILIES,
        "Microsoft JhengHei UI",
        "MingLiU_HKSCS-ExtB",
        "MingLiU_MSCS-ExtB",
        "Nirmala Text",
        "PMingLiU-ExtB",
        "Sans Serif Collection",
        "SimSun-ExtB",
        "SimSun-ExtG",
    }
)

# The outlines and their variations, which an instance of a face with HVAR does not need, and what no instance needs:
# hints and bitmaps. They are taken out before instancing.
_OUTLINES = ("glyf", "loca", "gvar")
_NOT_FOR_INSTANCES = (
    "cvar",
    "fpgm",
    "prep",
    "cvt ",
    "hdmx",
    "VDMX",
    "LTSH",
    "EBDT",
    "EBLC",
    "EBSC",
    "CBDT",
    "CBLC",
    "COLR",
    "CPAL",
    "SVG ",
    "sbix",
    "DSIG",
)


def user_font_folder() -> Path | None:
    """The user's own font folder, where Windows installs fonts for one user."""
    local = os.environ.get("LOCALAPPDATA") if sys.platform == "win32" else None
    return Path(local) / "Microsoft" / "Windows" / "Fonts" if local else None


def font_folders() -> list[Path]:
    """Windows' font folder and the user's own."""
    if sys.platform != "win32":
        return []
    folders = [Path(os.environ.get("SYSTEMROOT", r"C:\Windows")) / "Fonts", user_font_folder()]
    return [folder for folder in folders if folder is not None and folder.is_dir()]


def font_files(folders: list[Path]) -> Iterator[Path]:
    for folder in folders:
        for path in sorted(folder.iterdir(), key=lambda p: p.name.lower()):
            if path.is_file():
                yield path


def claimed(face: Mapping[str, Any]) -> bool:
    """Whether the Machine claims the face of an inventory's entry, by its family or its typographic family."""
    return not CLAIMED_FAMILIES.isdisjoint((face["family"], face["typographic_family"]))


def face_key(path: Path, index: int) -> str:
    return f"{path.stem.lower()}-{index}"


@dataclass(frozen=True)
class _Instance:
    """One named instance of a variable face, made and written in a process of its own."""

    path: Path
    index: int
    number: int
    coordinates: dict[str, float]
    out: Path


class _KnownVariations(dict[int, int]):
    """The variation indices that GDEF's store has, each as itself, and no variation for any other."""

    def __init__(self, font: TTFont) -> None:
        store = font["GDEF"].table.VarStore
        super().__init__(
            ((outer << 16) + inner, (outer << 16) + inner)
            for outer, data in enumerate(store.VarData)
            for inner in range(data.ItemCount)
        )

    def __missing__(self, index: int) -> int:
        return NO_VARIATION_INDEX


def drop_unknown_variations(font: TTFont) -> None:
    """Makes GPOS values whose variation index GDEF's store lacks vary by nothing, as OpenType says they do.

    Segoe UI Variable has some, and fontTools' instancer stops at one.
    """
    if "GPOS" in font and "GDEF" in font and getattr(font["GDEF"].table, "VarStore", None) is not None:
        font["GPOS"].table.remap_device_varidxes(_KnownVariations(font))


def _write_instance(job: _Instance) -> str | None:
    """Writes an instance's numbers, and gives the kind of error that stopped it, if one did."""
    if job.out.exists():
        return None
    try:
        # The instance from the file anew, its tables read as the instancer asks for them. A face with HVAR takes its
        # advances from it, so its outlines are left out; one without varies them by gvar's phantom points alone.
        font = TTFont(str(job.path), fontNumber=job.index)
        unused = (*_OUTLINES, *_NOT_FOR_INSTANCES) if "HVAR" in font else _NOT_FOR_INSTANCES
        for tag in unused:
            if tag in font:
                del font[tag]
        drop_unknown_variations(font)
        instancer.instantiateVariableFont(font, job.coordinates, inplace=True, optimize=False, updateFontNames=False)
        numbers = face_numbers(font)
        numbers["instance"] = {"number": job.number, "coordinates": job.coordinates}
        write_json(job.out, numbers)
    except Exception as error:  # As below: the kind of error alone.
        return type(error).__name__
    return None


def _face_numbers(font: TTFont, path: Path) -> dict[str, Any]:
    """A face's numbers, from an earlier run's file if there is one."""
    if path.exists():
        numbers: dict[str, Any] = json.loads(path.read_text(encoding="utf-8"))
        return numbers
    numbers = face_numbers(font)
    write_json(path, numbers)
    return numbers


class UserFontError(ValueError):
    """A font of the user's own is in a family that the Machine claims."""


def read_file(path: Path, faces_folder: Path) -> tuple[dict[str, Any], list[_Instance]]:
    """Writes the numbers of each face of a font file into `faces_folder`, and gives the file's entry and the named
    instances to make.

    Raises UserFontError before it writes anything of a claimed face in the user's own font folder.
    """
    entry: dict[str, Any] = {
        "file": path.name,
        "folder": path.parent.name,
        "size": path.stat().st_size,
        "sha256": sha256_of(path),
        "faces": [],
    }
    jobs: list[_Instance] = []
    if path.suffix.lower() not in FONT_SUFFIXES:
        return entry, jobs
    try:
        fonts = open_faces(path)
    except Exception as error:  # A file fontTools cannot read is listed with the kind of error alone.
        entry["error"] = type(error).__name__
        return entry, jobs
    for index, font in enumerate(fonts):
        key = face_key(path, index)
        face: dict[str, Any] = {"key": key, "index": index}
        entry["faces"].append(face)
        try:
            names = NameGuard(font)
            face["family"] = names.english(1)
            face["typographic_family"] = names.english(16)
            if not claimed(face):
                face["claimed"] = False
                face["names"] = names.all()
                continue
            if path.parent == user_font_folder():
                raise UserFontError(f"{path.name} is the user's own font, in a family that the Machine claims")
            numbers = _face_numbers(font, faces_folder / f"{key}.json")
            face["names"] = numbers["names"]
            face["revision"] = numbers["revision"]
            if numbers["refused_names"]:
                # Names of allowed IDs whose text the guard's safety net refused: the face and the IDs, to look at.
                face["refused_names"] = numbers["refused_names"]
                print(f"{path.name} face {index}: refused name IDs {numbers['refused_names']}", flush=True)
            face["variable"] = numbers["variation"] is not None
            if numbers["variation"] is not None:
                face["instances"] = len(numbers["variation"]["instances"])
                jobs += [
                    _Instance(
                        path,
                        index,
                        number,
                        instance["coordinates"],
                        faces_folder / f"{key}-i{number}.json",
                    )
                    for number, instance in enumerate(numbers["variation"]["instances"])
                ]
        except UserFontError:
            raise
        except Exception as error:  # As above, for one face.
            face["error"] = type(error).__name__
    return entry, jobs


def inventory(folders: list[Path], out: Path, *, workers: int) -> list[dict[str, Any]]:
    """Every file of `folders`, its faces' numbers and its named instances' written into `out`/faces.

    The instancer takes seconds for an instance of a face with much kerning, so `workers` processes make them. A face
    goes by its file's name, so two font files of one name, such as a user's own copy of a font of Windows, are refused.
    So is a font of the user's own in a family that the Machine claims, with which Chrome would measure.
    """
    paths = list(font_files(folders))
    stems = Counter(path.stem.lower() for path in paths if path.suffix.lower() in FONT_SUFFIXES)
    shared = sorted(stem for stem, count in stems.items() if count > 1)
    if shared:
        raise ValueError(f"more than one font file has the name {', '.join(shared)}")
    faces_folder = out / "faces"
    faces_folder.mkdir(parents=True, exist_ok=True)
    entries: list[dict[str, Any]] = []
    jobs: list[_Instance] = []
    for path in paths:
        entry, more = read_file(path, faces_folder)
        entries.append(entry)
        jobs += more
    with ProcessPoolExecutor(max_workers=workers) as pool:
        errors = list(pool.map(_write_instance, jobs))
    faces = {(entry["file"], face["index"]): face for entry in entries for face in entry["faces"]}
    for job, error in zip(jobs, errors, strict=True):
        if error is not None:
            faces[(job.path.name, job.index)].setdefault("instance_errors", {})[str(job.number)] = error
    return entries
