"""Collects D's numbers on the Windows machine of the release routine into a folder, one section at a time.

    system.json         Windows' version, its registry's list of fonts and their substitutes
    inventory.json      every font file: name, size, SHA-256 and its faces' names
    faces/*.json        each face's numbers, and each named instance's of a variable face
    gdi.json            DirectWrite's widths of the characters of the fonts with bitmap strikes, at their strike sizes
                        in its GDI mode, and as it makes them bold
    families.json       DirectWrite's font families, their fonts' weights, stretches and styles, and which font it takes
                        for others
    chrome/*.json       what Chrome measures: faces used, also by whole runs, fallback, emoji sequences, strike sizes,
                        names, also those in other languages, matching, the compatibility ideographs and characters
                        that no font has, runs under settings of CSS, Arabic's joined letters and the fonts' ligatures
                        with and without CSS's leave at scale 1; metrics and runs at every scale

    inputs.json         what the sections were taken from

A section whose file is there is not run again, so a run that stops can go on, but only from the same Windows, Chrome,
font files and options. Only names, versions, hashes and numbers are written.
"""

import json
import platform
import sys
import tempfile
from collections.abc import Callable, Iterable, Mapping, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from tools.fonts import bitmaps, cases, chrome, directwrite
from tools.fonts.chrome import DevTools
from tools.fonts.faces import characters_and_glyphs, ranges, runs, sha256_of
from tools.fonts.files import unfinished, write_json
from tools.fonts.inventory import font_files, inventory

_SAMPLE = "H"
_LANGUAGE = "en-US"
_EMOJI_FAMILY = "Segoe UI Emoji"
_EMOJI_SIZE = 2048.0
_ITALIC = 0x1
# At which a face of 2048 units an em, as most are, is as wide as its units say.
_UNITS_SIZE = 2048.0
_BEH = 0x0628
# How many of a lookup's substitutions are measured.
_OF_A_LOOKUP = 8

# The name IDs that families and local() go by.
_FAMILY, _FULL_NAME, _POSTSCRIPT_NAME, _TYPOGRAPHIC_FAMILY = 1, 4, 6, 16

# What a run can be told to measure. "chrome" stands for all that Chrome measures.
_CHROME_SECTIONS = frozenset(
    {
        "chrome", "browser", "metrics", "check", "faces-used", "texts-used", "names", "other-names", "matching",
        "compatibility", "missing", "fallback", "fallback-samples", "strikes", "emoji", "settings", "joined",
        "ligatures",
    }
)  # fmt: skip
SECTIONS = frozenset({"system", "inventory", "gdi", "families"}) | _CHROME_SECTIONS


@dataclass(frozen=True)
class Options:
    out: Path
    folders: list[Path]
    chrome: Path | None
    emoji_test: Path | None
    scales: tuple[float, ...] = (1.0, 1.25, 1.5, 2.0)
    workers: int = 4
    sections: frozenset[str] = field(default_factory=frozenset[str])
    switches: tuple[str, ...] = ()
    seed: bool = False


def _load(path: Path) -> Any:
    return json.loads(path.read_text(encoding="utf-8"))


def _stamp(path: Path) -> list[int]:
    stat = path.stat()
    return [stat.st_size, stat.st_mtime_ns]


def check_inputs(options: Options) -> None:
    """Writes what this run takes its numbers from into OUT, or stops if OUT holds numbers taken from something else.

    A run without Chrome or without the emoji says nothing of them, so a later one can add their sections.
    """
    if options.emoji_test is not None:
        cases.emoji_sequences(options.emoji_test)  # Raises for a list that the emoji's section could not take.
    inputs: dict[str, Any] = {
        "windows": system_numbers().get("windows"),
        "fonts": [[path.parent.name, path.name, *_stamp(path)] for path in font_files(options.folders)],
        "chrome": None
        if options.chrome is None
        else {"file": _stamp(options.chrome), "switches": [*options.switches], "seed": options.seed},
        "emoji_test": None if options.emoji_test is None else sha256_of(options.emoji_test),
    }
    given = {name: value for name, value in inputs.items() if value is not None}
    path = options.out / "inputs.json"
    before: dict[str, Any] = _load(path) if path.exists() else {}
    if not before and any(item != unfinished(path) for item in options.out.iterdir()):
        raise ValueError(f"{options.out} is not empty, and has no inputs.json of an earlier run")
    changed = [name for name, value in given.items() if name in before and before[name] != value]
    if changed:
        raise ValueError(f"{options.out} has numbers of another {' and '.join(changed)}: give a new folder")
    write_json(path, before | given)


def system_numbers() -> dict[str, Any]:
    """Windows' version and its registry's fonts, which say what the machine has installed and under which names."""
    out: dict[str, Any] = {"python": platform.python_version(), "platform": sys.platform}
    if sys.platform != "win32":
        return out
    import winreg

    def values(root: int, key: str) -> dict[str, Any]:
        found: dict[str, Any] = {}
        try:
            with winreg.OpenKey(root, key) as opened:
                index = 0
                while True:
                    try:
                        name, value, _ = winreg.EnumValue(opened, index)
                    except OSError:
                        return found
                    found[name] = value
                    index += 1
        except OSError:
            return found

    version = values(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\Windows NT\CurrentVersion")
    out["windows"] = {k: version.get(k) for k in ("ProductName", "DisplayVersion", "CurrentBuild", "UBR", "EditionID")}
    # Font files by name alone: the registry gives paths for a user's own fonts, which say where the user's folder is.
    fonts = values(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts")
    out["fonts"] = {name: Path(str(file)).name for name, file in fonts.items()}
    user = values(winreg.HKEY_CURRENT_USER, r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts")
    out["user_fonts"] = {name: Path(str(file)).name for name, file in user.items()}
    out["substitutes"] = values(
        winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontSubstitutes"
    )
    return out


@dataclass
class Machine:
    """What the Chrome and GDI sections need from the inventory and the faces' numbers."""

    faces: dict[str, dict[str, Any]]

    @classmethod
    def read(cls, out: Path) -> "Machine":
        files: list[dict[str, Any]] = _load(out / "inventory.json")
        faces: dict[str, dict[str, Any]] = {}
        for entry in files:
            for face in entry["faces"]:
                path = out / "faces" / f"{face['key']}.json"
                if path.exists():
                    faces[face["key"]] = {"file": entry["file"], "index": face["index"], **_load(path)}
        return cls(faces)

    def families(self) -> list[str]:
        """The faces' family names in US English: their GDI family and their typographic family."""
        out: set[str] = set()
        for face in self.faces.values():
            out |= {name for name in (_english(face, 1), _english(face, 16)) if name}
        return sorted(out)

    def local_names(self) -> list[str]:
        """The names that local() matches a face by: its full name and its PostScript name."""
        out: set[str] = set()
        for face in self.faces.values():
            out |= {name for name in (_english(face, 4), _english(face, 6)) if name}
            variation = face.get("variation")
            family = _english(face, 16) or _english(face, 1)
            instances: list[dict[str, Any]] = variation["instances"] if variation else []
            for instance in instances:
                if instance["postscript"]:
                    out.add(instance["postscript"])
                if instance["subfamily"] and family:
                    out.add(f"{family} {instance['subfamily']}")
        return sorted(out)

    def other_names(self, *name_ids: int) -> dict[str, str]:
        """The faces' names of `name_ids` in the languages other than US English, each with the key of its first face.

        A name that a face has in US English too is left out.
        """
        english = {text for face in self.faces.values() for i in name_ids if (text := _english(face, i))}
        out: dict[str, str] = {}
        for key, face in sorted(self.faces.items()):
            for name_id in name_ids:
                for _, text in face["names"].get(str(name_id), []):
                    if text not in english:
                        out.setdefault(str(text), key)
        return out

    def covered(self) -> set[int]:
        out: set[int] = set()
        for face in self.faces.values():
            for first, values in face["advances"]:
                out.update(range(first, first + len(values)))
        return out

    def sample_of(self, family: str | None) -> str:
        """A character that `family`'s faces cover, so that Chrome uses the family for it, if the machine has it.

        A symbol face covers "H" too: DirectWrite maps U+0020 to U+00FF to its characters at U+F020 to U+F0FF.
        """
        for face in self.faces.values():
            if family in (_english(face, 1), _english(face, 16)):
                if face["symbol"] or _covers(face, ord(_SAMPLE)):
                    return _SAMPLE
                return next((chr(c) for c in _code_points(face) if c > 0x20), _SAMPLE)
        return _SAMPLE

    def strike_faces(self) -> list[dict[str, Any]]:
        """The faces that measure with GDI's widths at some size, with their family, weight and style for CSS."""
        out: list[dict[str, Any]] = []
        for key, face in sorted(self.faces.items()):
            family = _english(face, 1)
            if family is None:
                continue
            sizes = bitmaps.gdi_sizes(face["bitmaps"], family)
            if sizes:
                os2: dict[str, Any] = face["metrics"]["os2"] or {}
                out.append(
                    {
                        "key": key,
                        "family": family,
                        "weight": os2.get("weight", 400),
                        "italic": bool(os2.get("selection", 0) & _ITALIC),
                        "sizes": sizes,
                    }
                )
        return out


def _english(face: dict[str, Any], name_id: int) -> str | None:
    for language, text in face["names"].get(str(name_id), []):
        if language == 0x409:
            return str(text)
    return None


def _covers(face: dict[str, Any], code_point: int) -> bool:
    return any(first <= code_point < first + len(values) for first, values in face["advances"])


def _code_points(face: dict[str, Any]) -> Iterable[int]:
    for first, values in face["advances"]:
        yield from range(first, first + len(values))


def strike_text(face: dict[str, Any]) -> str:
    """The characters a strike face is measured with: printable ASCII if it has it, else its first characters."""
    text = "".join(c for c in cases.STRIKE_TEXT if _covers(face, ord(c)))
    if len(text) >= len(cases.STRIKE_TEXT) // 2:
        return text
    return "".join(chr(c) for c in _code_points(face) if c > 0x20)[: len(cases.STRIKE_TEXT)]


def strike_widths(machine: Machine, folders: Sequence[Path]) -> dict[str, Any]:
    """DirectWrite's width of each character of each strike face, as it is and as DirectWrite makes it bold.

    In pixels, as runs of code points, at each whole size that Chrome measures with at one of the face's strike sizes.
    `bold_design` holds the characters by how much the bold widens their design advance.
    """
    paths = {path.name: path for path in font_files(list(folders))}
    out: dict[str, Any] = {}
    for strike in machine.strike_faces():
        face = machine.faces[strike["key"]]
        path, upem = paths[face["file"]], face["metrics"]["units_per_em"]
        characters, glyphs = characters_and_glyphs(path, face["index"])
        # A size up to half a pixel below the next one measures at the next one.
        sizes = sorted({size + up for size in strike["sizes"] for up in (0, 1)})
        widths: dict[str, dict[str, Any]] = {}
        design: dict[str, list[int]] = {}
        uneven = 0
        for name, simulations in (("plain", directwrite.NO_SIMULATIONS), ("bold", directwrite.BOLD_SIMULATION)):
            with directwrite.FontFace(path, face["index"], simulations) as opened:
                design[name] = opened.design_advances(glyphs)
                widths[name] = {}
                for size in sizes:
                    units = opened.gdi_advances(glyphs, size)
                    pixels = [bitmaps.pixels_of(advance, size, upem) for advance in units]
                    uneven += sum(
                        bitmaps.units_of(wide, size, upem) != advance
                        for wide, advance in zip(pixels, units, strict=True)
                    )
                    widths[name][str(size)] = runs(dict(zip(characters, pixels, strict=True)))
        read = {first + place: advance for first, row in face["advances"] for place, advance in enumerate(row)}
        if design["plain"] != [read[character] for character in characters]:
            raise ValueError(f"DirectWrite's design advances of {strike['key']} are not its file's")
        widened: dict[int, list[int]] = {}
        for character, plain, bold in zip(characters, design["plain"], design["bold"], strict=True):
            widened.setdefault(bold - plain, []).append(character)
        out[strike["key"]] = {
            **strike,
            "widths": widths["plain"],
            "bold_widths": widths["bold"],
            "bold_design": {str(wider): ranges(found) for wider, found in sorted(widened.items())},
            # How many of DirectWrite's answers are not a whole number of pixels in design units: none, as Skia expects.
            "uneven": uneven,
        }
    return out


def _font(
    family: str | None, size: float, weight: int = 400, style: str = "normal", lang: str | None = None
) -> dict[str, Any]:
    font: dict[str, Any] = {"family": family, "size": size, "weight": weight, "style": style}
    if lang:
        font["lang"] = lang
    return font


def _used(page: DevTools, case_list: Sequence[tuple[dict[str, Any], str]]) -> list[list[list[Any]]]:
    return chrome.platform_fonts_of(page, [{"font": font, "text": text} for font, text in case_list])


def faces_used(page: DevTools, machine: Machine, families: Sequence[str | None]) -> dict[str, Any]:
    """Which face each family gives at each weight and style, by the platform fonts Chrome used for a sample."""
    keys = [(family, weight, style) for family in families for weight in cases.WEIGHTS for style in cases.STYLES]
    fonts = _used(page, [(_font(f, 16.0, w, s), machine.sample_of(f)) for f, w, s in keys])
    return {"cases": [list(key) for key in keys], "fonts": fonts}


def texts_used(page: DevTools, families: Sequence[str | None]) -> dict[str, Any]:
    """Which faces Chrome drew each of the runs that `check` measures with, and how many glyphs of each."""
    keys = [(family, text) for family in families for text in range(len(cases.TEXTS))]
    fonts = _used(page, [(_font(family, 16.0, lang="en"), cases.TEXTS[text]) for family, text in keys])
    return {"cases": [list(key) for key in keys], "fonts": fonts}


def fallback(page: DevTools, machine: Machine) -> dict[str, Any]:
    """The fonts Chrome falls back to for each code point the faces cover, in the page's default family."""
    each, _ = cases.fallback_code_points(machine.covered())
    fonts = _used(page, [(_font(None, 16.0), chr(c)) for c in each])
    return {"code_points": each, "fonts": fonts}


def fallback_samples(page: DevTools, machine: Machine) -> dict[str, Any]:
    """Fallback for samples of every script by language and generic family, and in bold and italic."""
    _, samples = cases.fallback_code_points(machine.covered())
    keys: list[tuple[int, str | None, str | None, int, str]] = [
        (c, family, lang, 400, "normal")
        for c in samples
        for family in cases.SAMPLE_FAMILIES
        for lang in cases.SAMPLE_LANGUAGES
    ]
    keys += [(c, None, None, weight, style) for c in samples for weight, style in ((700, "normal"), (400, "italic"))]
    fonts = _used(page, [(_font(family, 16.0, weight, style, lang), chr(c)) for c, family, lang, weight, style in keys])
    return {"cases": [list(key) for key in keys], "fonts": fonts}


def emoji(page: DevTools, sequences: Sequence[str]) -> dict[str, Any]:
    """Each emoji sequence's width in Segoe UI Emoji's units, and in the default family, and the fonts it used."""
    in_emoji = chrome.widths_of(page, [(_font(_EMOJI_FAMILY, _EMOJI_SIZE), s) for s in sequences])
    in_default = chrome.widths_of(page, [(_font(None, _EMOJI_SIZE), s) for s in sequences])
    fonts = _used(page, [(_font(None, 16.0), s) for s in sequences])
    return {"size": _EMOJI_SIZE, "sequences": list(sequences), "emoji": in_emoji, "default": in_default, "fonts": fonts}


def strikes(page: DevTools, machine: Machine) -> dict[str, Any]:
    """Each strike face's characters one by one at every quarter device pixel from 4 to 24, at scale 1."""
    out: dict[str, Any] = {"sizes": list(cases.STRIKE_SIZES), "faces": {}}
    for strike in machine.strike_faces():
        text = strike_text(machine.faces[strike["key"]])
        style = "italic" if strike["italic"] else "normal"
        runs = [
            (_font(strike["family"], size + cases.DEVICE_SIZE_MARGIN, strike["weight"], style), character)
            for size in cases.STRIKE_SIZES
            for character in text
        ]
        out["faces"][strike["key"]] = {"text": text, "widths": chrome.widths_of(page, runs)}
    return out


def names(page: DevTools, machine: Machine) -> dict[str, Any]:
    families = cases.names(machine.families())
    local = cases.unique([*families, *machine.local_names()])
    return {"local": page.probe("locals", local), "installed": page.probe("installed", families)}


def other_names(page: DevTools, machine: Machine, substitutes: Mapping[str, str]) -> dict[str, Any]:
    """Whether Chrome finds a font by a name in another language than English or by one that Windows' registry
    substitutes, and how wide a text then is, beside its width by the English name."""
    families = machine.other_names(_FAMILY, _TYPOGRAPHIC_FAMILY)
    # Chrome compares names without regard to case, in every script.
    families |= {name.lower(): key for name, key in families.items()}
    rows = [
        (name, key, _english(machine.faces[key], _FAMILY), strike_text(machine.faces[key]), weight)
        for name, key in families.items()
        for weight in (400, 700)
    ]
    named = [(_font(name, 100.0, weight), text) for name, _, _, text, weight in rows]
    english = [(_font(family, 100.0, weight), text) for _, _, family, text, weight in rows]
    # The registry gives some names with the number of a character set, as in "Arial CE,238".
    registry = cases.unique([name for whole in substitutes for name in (whole, whole.partition(",")[0])])
    unique = machine.other_names(_FULL_NAME, _POSTSCRIPT_NAME)
    texts = {key: strike_text(machine.faces[key]) for key in unique.values()}
    return {
        "families": [[name, key, family, weight] for name, key, family, _, weight in rows],
        "installed": page.probe("installed", list(families)),
        "fonts": _used(page, named),
        "widths": chrome.widths_of(page, named),
        "english_widths": chrome.widths_of(page, english),
        "substitutes": dict(substitutes),
        "substitutes_installed": page.probe("installed", registry),
        "substitutes_fonts": dict(
            zip(registry, _used(page, [(_font(name, 16.0), _SAMPLE) for name in registry]), strict=True)
        ),
        "local": [list(item) for item in unique.items()],
        "local_widths": page.probe("localWidths", [[name, texts[key]] for name, key in unique.items()]),
        "local_english_widths": page.probe(
            "localWidths", [[_english(machine.faces[key], _FULL_NAME), texts[key]] for key in unique.values()]
        ),
    }


def matching(page: DevTools, machine: Machine) -> dict[str, Any]:
    """Which face Chrome takes by a family's name with a weight or a width at its end, and at the weights, widths and
    slants that `faces_used` leaves out."""
    fonts: list[tuple[str, dict[str, Any]]] = []
    for family in machine.families():
        fonts += [
            (family, _font(f"{family} {suffix}", 16.0, weight))
            for suffix in cases.FAMILY_SUFFIXES
            for weight in (400, 700)
        ]
        fonts += [
            (family, _font(family, 16.0, weight, style)) for weight in cases.OTHER_WEIGHTS for style in cases.STYLES
        ]
        for weight in (400, 700):
            fonts += [(family, _font(family, 16.0, weight) | {"stretch": stretch}) for stretch in cases.STRETCHES]
            fonts += [(family, _font(family, 16.0, weight, slant)) for slant in cases.SLANTS]
    used = _used(page, [(font, machine.sample_of(family)) for family, font in fonts])
    return {"cases": [[family, font] for family, font in fonts], "fonts": used}


def compatibility(page: DevTools, machine: Machine) -> dict[str, Any]:
    """The fonts of each compatibility ideograph by language."""
    keys = [(c, lang) for c in cases.compatibility_ideographs(machine.covered()) for lang in cases.HAN_LANGUAGES]
    fonts = _used(page, [(_font(None, 16.0, lang=lang), chr(c)) for c, lang in keys])
    return {"cases": [list(key) for key in keys], "fonts": fonts}


def missing(page: DevTools, families: Sequence[str | None]) -> dict[str, Any]:
    """How wide a character that no font has is in each family."""
    keys = [(family, weight, c) for family in families for weight in (400, 700) for c in cases.MISSING_CHARACTERS]
    widths = chrome.widths_of(page, [(_font(family, cases.MISSING_SIZE, weight), chr(c)) for family, weight, c in keys])
    return {"cases": [list(key) for key in keys], "widths": widths}


def metrics(page: DevTools, families: Sequence[str | None]) -> dict[str, Any]:
    keys = [(f, cases.METRIC_SIZES[0], w, s) for f in families for w in cases.WEIGHTS for s in cases.STYLES]
    keys += [(f, size, 400, "normal") for f in families for size in cases.METRIC_SIZES[1:]]
    values = chrome.metrics_of(page, [_font(f, size, w, s) for f, size, w, s in keys])
    return {"cases": [list(key) for key in keys], "metrics": values}


def check(page: DevTools, families: Sequence[str | None], scale: float) -> dict[str, Any]:
    """Widths of runs in device pixels: every family and text at CSS sizes in the regular face, and at probe.js's
    device sizes in regular, bold, italic and bold italic."""
    keys: list[tuple[int, float, bool, int, str, int]] = []
    for index in range(len(families)):
        for text in range(len(cases.TEXTS)):
            keys += [(index, size, False, 400, "normal", text) for size in cases.CSS_SIZES]
            keys += [
                (index, size, True, weight, style, text)
                for size in cases.DEVICE_SIZES
                for weight in (400, 700)
                for style in cases.STYLES
            ]

    def css_size(size: float, device: bool) -> float:
        return (size + cases.DEVICE_SIZE_MARGIN) / scale if device else size

    runs = [
        (_font(families[f], css_size(size, device), weight, style, "en"), cases.TEXTS[text])
        for f, size, device, weight, style, text in keys
    ]
    return {
        "families": list(families),
        "texts": list(cases.TEXTS),
        "runs": [[*key, width] for key, width in zip(keys, chrome.widths_of(page, runs), strict=True)],
    }


def settings(page: DevTools, families: Sequence[str | None]) -> dict[str, Any]:
    """Widths of every family and text in the regular face under each of `cases.SETTINGS`."""
    texts, settings = range(len(cases.TEXTS)), range(len(cases.SETTINGS))
    keys = [
        (f, t, s, size) for f in range(len(families)) for t in texts for s in settings for size in cases.SETTING_SIZES
    ]
    runs = [
        (_font(families[f], size, lang="en") | {"css": dict([cases.SETTINGS[s]])}, cases.TEXTS[t])
        for f, t, s, size in keys
    ]
    return {
        "families": list(families),
        "texts": list(cases.TEXTS),
        "settings": [list(setting) for setting in cases.SETTINGS],
        "runs": [[*key, width] for key, width in zip(keys, chrome.widths_of(page, runs), strict=True)],
    }


def joined(page: DevTools, machine: Machine) -> dict[str, Any]:
    """Widths of Arabic's letters as they join, in each face that has them."""
    out: dict[str, Any] = {"size": _UNITS_SIZE, "faces": {}}
    for key, face in sorted(machine.faces.items()):
        family = _english(face, _FAMILY)
        if family is None or "instance" in face or not _covers(face, _BEH):
            continue
        os2: dict[str, Any] = face["metrics"]["os2"] or {}
        style = "italic" if os2.get("selection", 0) & _ITALIC else "normal"
        font = _font(family, _UNITS_SIZE, os2.get("weight", 400), style, "en")
        texts = cases.joined_texts(_code_points(face))
        widths = chrome.widths_of(page, [(font, text) for text in texts])
        out["faces"][key] = {"font": font, "texts": texts, "widths": widths}
    return out


def typed_substitutions(face: dict[str, Any]) -> list[tuple[str, int, str]]:
    """What a page can type of each lookup of a face's ligatures and swaps: [which of them, lookup, text] each.

    Those come first whose width tells whether the glyphs were substituted.
    """
    advances: dict[int, int] = {}
    for first, values in face["advances"]:
        advances |= zip(range(first, first + len(values)), values, strict=True)
    nothing: dict[str, Any] = {"lookups": {}}
    of_lookups: dict[tuple[str, int], list[tuple[list[int], int]]] = {}
    for index, lookup in (face["ligatures"] or nothing)["lookups"].items():
        of_lookups["ligatures", int(index)] = [(parts, advance) for parts, advance, _ in lookup["sequences"]]
    for index, lookup in (face["swaps"] or nothing)["lookups"].items():
        of_lookups["swaps", int(index)] = [([character], advance) for character, advance, _ in lookup]
    out: list[tuple[str, int, str]] = []
    for (kind, index), rows in of_lookups.items():
        telling: dict[bool, list[str]] = {True: [], False: []}
        for parts, advance in rows:
            if all(part in advances for part in parts) and (text := cases.typed(parts)) is not None:
                telling[sum(advances[part] for part in parts) != advance].append(text)
        texts = cases.unique([*telling[True], *telling[False]])
        out += [(kind, index, text) for text in texts[:_OF_A_LOOKUP]]
    return out


def ligatures(page: DevTools, machine: Machine) -> dict[str, Any]:
    """Widths of text that each face's lookups substitute glyphs of, as CSS has it and with its ligatures off, both
    without kerning."""
    out: dict[str, Any] = {"size": _UNITS_SIZE, "faces": {}}
    for key, face in sorted(machine.faces.items()):
        name = _english(face, _POSTSCRIPT_NAME)
        if name is None or "instance" in face or not (rows := typed_substitutions(face)):
            continue
        settings = ({"font-kerning": "none"}, {"font-kerning": "none", "font-variant-ligatures": "none"})
        on, off = (
            page.probe("widthsBy", name, [[{"size": _UNITS_SIZE, "css": css}, text] for *_, text in rows])
            for css in settings
        )
        out["faces"][key] = {"cases": [list(row) for row in rows], "on": on, "off": off}
    return out


def browser(page: DevTools, options: Options, scale: float) -> dict[str, Any]:
    """Which Chrome measured, and how it started.

    Raises RuntimeError on Windows if Chrome does not run in US English, whose fallback fonts are the Persona's.
    """
    language: str = page.run("navigator.language")
    if sys.platform == "win32" and language != _LANGUAGE:
        raise RuntimeError(f"Chrome runs in {language}, not {_LANGUAGE}")
    return {
        "product": page.call("Browser.getVersion")["product"],
        "switches": chrome.measuring_switches(scale, options.switches),
        "seeded": options.seed,
        "ratio": page.run("devicePixelRatio"),
        "language": language,
    }


def _scale_name(scale: float) -> str:
    return f"{scale:g}"


def chrome_sections(options: Options, machine: Machine, scale: float) -> dict[str, Callable[[DevTools], object]]:
    families = cases.families(machine.families())
    sections: dict[str, Callable[[DevTools], object]] = {
        "browser": lambda page: browser(page, options, scale),
        "metrics": lambda page: metrics(page, families),
        "check": lambda page: check(page, families, scale),
    }
    if scale == 1:
        sections |= {
            "faces-used": lambda page: faces_used(page, machine, families),
            "texts-used": lambda page: texts_used(page, families),
            "names": lambda page: names(page, machine),
            "other-names": lambda page: other_names(page, machine, system_numbers().get("substitutes", {})),
            "matching": lambda page: matching(page, machine),
            "compatibility": lambda page: compatibility(page, machine),
            "missing": lambda page: missing(page, families),
            "fallback": lambda page: fallback(page, machine),
            "fallback-samples": lambda page: fallback_samples(page, machine),
            "strikes": lambda page: strikes(page, machine),
            "settings": lambda page: settings(page, families),
            "joined": lambda page: joined(page, machine),
            "ligatures": lambda page: ligatures(page, machine),
        }
        if options.emoji_test is not None:
            sequences = cases.emoji_sequences(options.emoji_test)
            sections["emoji"] = lambda page: emoji(page, sequences)
    return {
        f"{name}-{_scale_name(scale)}": make
        for name, make in sections.items()
        if _wanted(options, "chrome") or _wanted(options, name)
    }


def _wanted(options: Options, name: str) -> bool:
    return not options.sections or name in options.sections


def collect(options: Options) -> None:
    out = options.out
    if unknown := sorted(options.sections - SECTIONS):
        raise ValueError(f"no section is named {', '.join(unknown)}")
    out.mkdir(parents=True, exist_ok=True)
    check_inputs(options)
    if _wanted(options, "system"):
        chrome.write_section(out, "system", system_numbers)
    if _wanted(options, "inventory"):
        chrome.write_section(
            out,
            "inventory",
            lambda: inventory(options.folders, out, workers=options.workers),
        )
    measures_gdi = sys.platform == "win32" and _wanted(options, "gdi")
    measures_chrome = options.chrome is not None and (not options.sections or options.sections & _CHROME_SECTIONS)
    if sys.platform == "win32" and _wanted(options, "families"):
        chrome.write_section(out, "families", lambda: directwrite.families(cases.MATCHED_WEIGHTS))
    if not measures_gdi and not measures_chrome:
        return
    machine = Machine.read(out)
    if measures_gdi:
        chrome.write_section(out, "gdi", lambda: strike_widths(machine, options.folders))
    if options.chrome is None or not measures_chrome:
        return
    folder = out / "chrome"
    folder.mkdir(exist_ok=True)
    profiles = out / "profiles"
    for scale in options.scales:
        sections = {
            name: make
            for name, make in chrome_sections(options, machine, scale).items()
            if not (folder / f"{name}.json").exists()
        }
        if not sections:
            continue
        # A new user data directory for every start of Chrome.
        profiles.mkdir(exist_ok=True)
        profile = Path(tempfile.mkdtemp(prefix=f"{_scale_name(scale)}-", dir=profiles))

        def work(page: DevTools, sections: dict[str, Callable[[DevTools], object]] = sections) -> None:
            for name, make in sections.items():
                chrome.write_section(folder, name, lambda make=make: make(page))

        if options.seed:
            chrome.seed_profile(options.chrome, profile)
        chrome.with_page(options.chrome, profile, chrome.measuring_switches(scale, options.switches), work)
