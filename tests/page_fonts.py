"""Fonts that tests make for a Page to load, whose letters are as wide as the test says."""

import struct
from collections.abc import Mapping

UNITS_PER_EM = 1000
# How tall the box is that each glyph draws, but for that of x, which is as tall as the font says: Chrome on macOS takes
# the x-height from the glyph.
_BOX_HEIGHT = 500


def font(
    advances: Mapping[str, int],
    *,
    ascent: int = 800,
    descent: int = 200,
    line_gap: int = 0,
    x_height: int = 500,
    kerning: Mapping[str, int] | None = None,
    side_bearing: int = 0,
) -> bytes:
    """Return a TrueType font with a glyph for each character of `advances`, all of them below U+10000. The advances and
    the metrics are in thousandths of the font size, and so are what `kerning` adds between two characters and
    `side_bearing`, which each glyph leaves free at both sides of what it draws. Without one, the ink of a glyph goes past
    its advance on Windows, where smoothing adds a pixel at each side, and not on macOS."""
    characters = sorted(advances)
    widths = [500, *(advances[character] for character in characters)]
    heights = [_BOX_HEIGHT, *(x_height if character == "x" else _BOX_HEIGHT for character in characters)]
    glyphs = [_box(width, height, side_bearing) for width, height in zip(widths, heights, strict=True)]
    offsets = [sum(map(len, glyphs[:index])) for index in range(len(glyphs) + 1)]
    first, last = ord(characters[0]), ord(characters[-1])
    tables = {
        b"OS/2": struct.pack(
            ">HhHHH10hh10s4I4sHHHhhhHHIIhhHHH",
            *(4, 600, 400, 5, 0, 650, 600, 0, 75, 650, 600, 0, 350, 50, 300, 0),
            *(bytes(10), 1, 0, 0, 0, b"TEST", 0x40, first, last, ascent, -descent, line_gap, ascent, descent),
            *(1, 0, x_height, 700, 0, 32, 1),
        ),
        b"cmap": _character_map([ord(character) for character in characters]),
        b"glyf": b"".join(glyphs),
        b"head": struct.pack(
            ">IIIIHHQQ4hHHhhh",
            *(0x10000, 0x10000, 0, 0x5F0F3CF5, 3, UNITS_PER_EM, 0, 0, 0, 0, max(widths), max(heights), 0, 8, 2, 1, 0),
        ),
        b"hhea": struct.pack(
            ">IhhhH11hH",
            *(0x10000, ascent, -descent, line_gap, max(widths), 0, 0, max(widths), 1, 0, 0, 0, 0, 0, 0, 0),
            len(widths),
        ),
        b"hmtx": b"".join(struct.pack(">Hh", width, side_bearing) for width in widths),
        b"loca": struct.pack(f">{len(offsets)}I", *offsets),
        b"maxp": struct.pack(">I14H", 0x10000, len(widths), 4, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0),
        b"name": _names({1: "Test", 2: "Regular", 3: "Test", 4: "Test", 5: "Version 1.0", 6: "Test"}),
        b"post": struct.pack(">IIhhI4I", 0x30000, 0, -100, 50, 0, 0, 0, 0, 0),
    }
    if kerning:
        tables[b"kern"] = _kerning(
            {
                (characters.index(left) + 1, characters.index(right) + 1): value
                for (left, right), value in kerning.items()
            }
        )
    return _file(tables)


def _file(tables: Mapping[bytes, bytes]) -> bytes:
    power = len(tables).bit_length() - 1
    search = 16 << power
    directory = struct.pack(">IHHHH", 0x10000, len(tables), search, power, len(tables) * 16 - search)
    body = b""
    start = len(directory) + 16 * len(tables)
    for tag, data in sorted(tables.items()):
        padded = data + bytes(-len(data) % 4)
        checksum = sum(struct.unpack(f">{len(padded) // 4}I", padded)) & 0xFFFFFFFF
        directory += struct.pack(">4sIII", tag, checksum, start + len(body), len(data))
        body += padded
    return directory + body


def _box(width: int, height: int, side_bearing: int) -> bytes:
    """A glyph of one contour, whose four points go around its box from the baseline."""
    left, right = side_bearing, width - side_bearing
    x = struct.pack(">4h", left, 0, right - left, 0)
    y = struct.pack(">4h", 0, height, 0, -height)
    glyph = struct.pack(">5hHH", 1, left, 0, right, height, 3, 0) + b"\x01" * 4 + x + y
    return glyph + bytes(-len(glyph) % 4)


def _character_map(code_points: list[int]) -> bytes:
    """A map with a segment for each character, whose glyphs follow .notdef in order."""
    segments = [*((point, index - point) for index, point in enumerate(code_points, 1)), (0xFFFF, 1)]
    count = len(segments)
    power = count.bit_length() - 1
    points = struct.pack(f">{count}H", *(point for point, _ in segments))
    deltas = struct.pack(f">{count}H", *(delta & 0xFFFF for _, delta in segments))
    search = 2 << power
    head = struct.pack(">7H", 4, 16 + 8 * count, 0, 2 * count, search, power, 2 * count - search)
    table = head + points + bytes(2) + points + deltas + bytes(2 * count)
    return struct.pack(">HHHHI", 0, 1, 3, 1, 12) + table


def _kerning(pairs: Mapping[tuple[int, int], int]) -> bytes:
    """A table of one list of pairs of glyphs, for horizontal lines."""
    count = len(pairs)
    power = count.bit_length() - 1
    search = 6 << power
    records = b"".join(struct.pack(">HHh", left, right, value) for (left, right), value in sorted(pairs.items()))
    return struct.pack(">9H", 0, 1, 0, 14 + len(records), 1, count, search, power, 6 * count - search) + records


def _names(names: Mapping[int, str]) -> bytes:
    records = b""
    text = b""
    for name_id, name in names.items():
        data = name.encode("utf-16-be")
        records += struct.pack(">6H", 3, 1, 0x409, name_id, len(data), len(text))
        text += data
    return struct.pack(">HHH", 0, len(names), 6 + len(records)) + records + text
