"""What only DirectWrite knows of a machine's fonts, by the calls that Skia and Chrome make: widths and families.

The font files hold no device widths (no `hdmx`): at the sizes of a face's bitmap strikes Chrome measures with
`IDWriteFontFace::GetGdiCompatibleGlyphMetrics()`, whose widths come from the fonts' TrueType hints, and where a
family with strikes has no bold face, with the bold that DirectWrite makes up. Only DirectWrite gives those numbers.

Chrome finds a family and a face by DirectWrite's families, which are not those of the name table: DirectWrite puts all
weights, widths and slants of a design into one family, reads a face's weight from its names where they say another than
its OS/2 table, makes a family of each optical size of a variable face, and adds slanted copies of upright faces.
"""

import ctypes
import sys
from collections.abc import Generator, Sequence
from contextlib import contextmanager
from ctypes import wintypes
from pathlib import Path
from typing import Any

# dwrite.h's DWRITE_FONT_FACE_TYPE and DWRITE_FONT_SIMULATIONS.
_TRUETYPE = 1
_TRUETYPE_COLLECTION = 2
NO_SIMULATIONS = 0
BOLD_SIMULATION = 1

# Places in the interfaces' tables of functions, in dwrite.h's order.
_RELEASE = 2
_FACTORY_GET_SYSTEM_FONT_COLLECTION = 3
_FACTORY_CREATE_FONT_FILE_REFERENCE = 7
_FACTORY_CREATE_FONT_FACE = 9
_FACE_GET_DESIGN_GLYPH_METRICS = 10
_FACE_GET_GDI_COMPATIBLE_GLYPH_METRICS = 17
_COLLECTION_GET_FONT_FAMILY_COUNT = 3
_COLLECTION_GET_FONT_FAMILY = 4
_FAMILY_GET_FONT_COUNT = 4
_FAMILY_GET_FONT = 5
_FAMILY_GET_FAMILY_NAMES = 6
_FAMILY_GET_FIRST_MATCHING_FONT = 7
_FONT_GET_WEIGHT = 4
_FONT_GET_STRETCH = 5
_FONT_GET_STYLE = 6
_FONT_GET_FACE_NAMES = 8
_FONT_GET_INFORMATIONAL_STRINGS = 9
_FONT_GET_SIMULATIONS = 10
_STRINGS_GET_COUNT = 3
_STRINGS_FIND_LOCALE_NAME = 4
_STRINGS_GET_STRING_LENGTH = 7
_STRINGS_GET_STRING = 8

# dwrite.h's DWRITE_INFORMATIONAL_STRING_FULL_NAME and _POSTSCRIPT_NAME, its greatest DWRITE_FONT_STRETCH and
# DWRITE_FONT_STYLE.
_FULL_NAME = 16
_POSTSCRIPT_NAME = 17
_LAST_STRETCH = 9
_LAST_STYLE = 2


class _Guid(ctypes.Structure):
    _fields_ = (("a", wintypes.DWORD), ("b", wintypes.WORD), ("c", wintypes.WORD), ("d", ctypes.c_ubyte * 8))


class _GlyphMetrics(ctypes.Structure):
    _fields_ = (
        ("leftSideBearing", ctypes.c_int32),
        ("advanceWidth", ctypes.c_uint32),
        ("rightSideBearing", ctypes.c_int32),
        ("topSideBearing", ctypes.c_int32),
        ("advanceHeight", ctypes.c_uint32),
        ("bottomSideBearing", ctypes.c_int32),
        ("verticalOriginY", ctypes.c_int32),
    )


# IID_IDWriteFactory.
_FACTORY_ID = _Guid(0xB859EE5A, 0xD838, 0x4B5B, (ctypes.c_ubyte * 8)(0xA2, 0xE8, 0x1A, 0xDC, 0x7D, 0x93, 0xDB, 0x48))


def _call(interface: ctypes.c_void_p, place: int, types: Sequence[Any], *arguments: Any) -> None:
    """Calls the function at `place` in a COM interface's table, and raises OSError when it fails."""
    if sys.platform != "win32":
        raise OSError("DirectWrite is on Windows only")
    table = ctypes.cast(interface, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
    function = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, *types)(table[place] or 0)
    result = function(interface, *arguments)
    if result < 0:
        raise ctypes.WinError(result)


def _release(interface: ctypes.c_void_p) -> None:
    """Gives a COM interface back. `Release` answers with a count, so no answer of it is an error."""
    if sys.platform == "win32" and interface:
        table = ctypes.cast(interface, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
        ctypes.WINFUNCTYPE(wintypes.ULONG, ctypes.c_void_p)(table[_RELEASE] or 0)(interface)


def _number(interface: ctypes.c_void_p, place: int) -> int:
    """What the function at `place`, which takes nothing and cannot fail, answers."""
    if sys.platform != "win32":
        raise OSError("DirectWrite is on Windows only")
    table = ctypes.cast(interface, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
    return int(ctypes.WINFUNCTYPE(wintypes.UINT, ctypes.c_void_p)(table[place] or 0)(interface))


def _create_factory() -> ctypes.c_void_p:
    if sys.platform != "win32":
        raise OSError("DirectWrite is on Windows only")
    factory = ctypes.c_void_p()
    create = ctypes.WinDLL("dwrite").DWriteCreateFactory
    create.argtypes = (ctypes.c_int, ctypes.POINTER(_Guid), ctypes.POINTER(ctypes.c_void_p))
    create.restype = ctypes.c_long
    result = create(0, ctypes.byref(_FACTORY_ID), ctypes.byref(factory))
    if result < 0:
        raise ctypes.WinError(result)
    return factory


@contextmanager
def _opened(
    interface: ctypes.c_void_p, place: int, types: Sequence[Any], *arguments: Any
) -> Generator[ctypes.c_void_p]:
    """The interface that the function at `place` gives in its last argument, until the end of the block."""
    out = ctypes.c_void_p()
    _call(interface, place, (*types, ctypes.POINTER(ctypes.c_void_p)), *arguments, ctypes.byref(out))
    try:
        yield out
    finally:
        _release(out)


def _english(strings: ctypes.c_void_p) -> str | None:
    """The text of an IDWriteLocalizedStrings in US English, if it has one."""
    index, exists, length = wintypes.UINT(), wintypes.BOOL(), wintypes.UINT()
    _call(
        strings,
        _STRINGS_FIND_LOCALE_NAME,
        (wintypes.LPCWSTR, ctypes.POINTER(wintypes.UINT), ctypes.POINTER(wintypes.BOOL)),
        "en-us",
        ctypes.byref(index),
        ctypes.byref(exists),
    )
    if not exists.value:
        return None
    _call(
        strings,
        _STRINGS_GET_STRING_LENGTH,
        (wintypes.UINT, ctypes.POINTER(wintypes.UINT)),
        index.value,
        ctypes.byref(length),
    )
    text = ctypes.create_unicode_buffer(length.value + 1)
    _call(
        strings,
        _STRINGS_GET_STRING,
        (wintypes.UINT, wintypes.LPWSTR, wintypes.UINT),
        index.value,
        text,
        length.value + 1,
    )
    return text.value


def _informational(font: ctypes.c_void_p, name: int) -> str | None:
    strings, exists = ctypes.c_void_p(), wintypes.BOOL()
    _call(
        font,
        _FONT_GET_INFORMATIONAL_STRINGS,
        (ctypes.c_int, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(wintypes.BOOL)),
        name,
        ctypes.byref(strings),
        ctypes.byref(exists),
    )
    try:
        return _english(strings) if exists.value and strings else None
    finally:
        _release(strings)


def _font(font: ctypes.c_void_p) -> list[Any]:
    """A font of a family: its PostScript name, its full name and its face's, its weight, stretch and style, and what
    DirectWrite makes up of it, as DWRITE_FONT_SIMULATIONS."""
    with _opened(font, _FONT_GET_FACE_NAMES, ()) as names:
        face = _english(names)
    numbers = (_FONT_GET_WEIGHT, _FONT_GET_STRETCH, _FONT_GET_STYLE, _FONT_GET_SIMULATIONS)
    informational = [_informational(font, name) for name in (_POSTSCRIPT_NAME, _FULL_NAME)]
    return [*informational, face, *(_number(font, place) for place in numbers)]


def families(weights: Sequence[int]) -> list[dict[str, Any]]:
    """The machine's font families by their names in US English, each with its fonts in DirectWrite's order.

    `matches` has, for each stretch, each style and each of `weights`, the place in `fonts` of the one that DirectWrite
    takes for them, or the font itself if it is none of these.
    """
    out: list[dict[str, Any]] = []
    factory = _create_factory()
    try:
        # The collection comes before the question whether to look for new fonts, so `_opened` does not fit.
        collection = ctypes.c_void_p()
        _call(
            factory,
            _FACTORY_GET_SYSTEM_FONT_COLLECTION,
            (ctypes.POINTER(ctypes.c_void_p), wintypes.BOOL),
            ctypes.byref(collection),
            False,
        )
        try:
            for index in range(_number(collection, _COLLECTION_GET_FONT_FAMILY_COUNT)):
                with _opened(collection, _COLLECTION_GET_FONT_FAMILY, (wintypes.UINT,), index) as family:
                    out.append(_family(family, weights))
        finally:
            _release(collection)
    finally:
        _release(factory)
    return out


def _family(family: ctypes.c_void_p, weights: Sequence[int]) -> dict[str, Any]:
    with _opened(family, _FAMILY_GET_FAMILY_NAMES, ()) as names:
        name = _english(names)
    fonts: list[list[Any]] = []
    for index in range(_number(family, _FAMILY_GET_FONT_COUNT)):
        with _opened(family, _FAMILY_GET_FONT, (wintypes.UINT,), index) as font:
            fonts.append(_font(font))
    matches: list[list[list[Any]]] = []
    for stretch in range(1, _LAST_STRETCH + 1):
        of_stretch: list[list[Any]] = []
        for style in range(_LAST_STYLE + 1):
            found: list[Any] = []
            for weight in weights:
                arguments = (weight, stretch, style)
                with _opened(family, _FAMILY_GET_FIRST_MATCHING_FONT, (ctypes.c_int,) * 3, *arguments) as font:
                    numbers = _font(font)
                found.append(fonts.index(numbers) if numbers in fonts else numbers)
            of_stretch.append(found)
        matches.append(of_stretch)
    return {"name": name, "fonts": fonts, "matches": matches}


class FontFace:
    """A face of a TrueType font file, as Skia's IDWriteFontFace, to close after use."""

    _factory: ctypes.c_void_p
    _file: ctypes.c_void_p
    _face: ctypes.c_void_p

    def __init__(self, path: Path, index: int, simulations: int = NO_SIMULATIONS) -> None:
        if sys.platform != "win32":
            raise OSError("DirectWrite's widths are read on Windows only")
        self._factory, self._file, self._face = _create_factory(), ctypes.c_void_p(), ctypes.c_void_p()
        try:
            _call(
                self._factory,
                _FACTORY_CREATE_FONT_FILE_REFERENCE,
                (wintypes.LPCWSTR, ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)),
                str(path),
                None,
                ctypes.byref(self._file),
            )
            _call(
                self._factory,
                _FACTORY_CREATE_FONT_FACE,
                (
                    ctypes.c_int,
                    wintypes.UINT,
                    ctypes.POINTER(ctypes.c_void_p),
                    wintypes.UINT,
                    ctypes.c_int,
                    ctypes.POINTER(ctypes.c_void_p),
                ),
                _TRUETYPE_COLLECTION if path.suffix.lower() == ".ttc" else _TRUETYPE,
                1,
                ctypes.byref(self._file),
                index,
                simulations,
                ctypes.byref(self._face),
            )
        except OSError:
            self.close()
            raise

    def close(self) -> None:
        for interface in (self._face, self._file, self._factory):
            _release(interface)
            interface.value = None

    def __enter__(self) -> "FontFace":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()

    def design_advances(self, glyphs: Sequence[int]) -> list[int]:
        """Each glyph's advance in design units, as Chrome measures away from strike sizes."""
        out = (_GlyphMetrics * len(glyphs))()
        _call(
            self._face,
            _FACE_GET_DESIGN_GLYPH_METRICS,
            (ctypes.POINTER(wintypes.WORD), wintypes.UINT, ctypes.POINTER(_GlyphMetrics), wintypes.BOOL),
            (wintypes.WORD * len(glyphs))(*glyphs),
            len(glyphs),
            out,
            False,
        )
        return [metrics.advanceWidth for metrics in out]

    def gdi_advances(self, glyphs: Sequence[int], size: float) -> list[int]:
        """Each glyph's advance at `size` pixels in DirectWrite's GDI classic mode, in design units, as Skia asks."""
        out = (_GlyphMetrics * len(glyphs))()
        _call(
            self._face,
            _FACE_GET_GDI_COMPATIBLE_GLYPH_METRICS,
            (
                ctypes.c_float,
                ctypes.c_float,
                ctypes.c_void_p,
                wintypes.BOOL,
                ctypes.POINTER(wintypes.WORD),
                wintypes.UINT,
                ctypes.POINTER(_GlyphMetrics),
                wintypes.BOOL,
            ),
            size,
            1.0,
            None,
            False,
            (wintypes.WORD * len(glyphs))(*glyphs),
            len(glyphs),
            out,
            False,
        )
        return [metrics.advanceWidth for metrics in out]
