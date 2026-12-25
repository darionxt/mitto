# fontTools has no types, and only the fonts dependency group installs it.
# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
"""Font files of our own that a page loads, one for each way in which Chrome on Windows measures such a file.

Chrome gives most files to DirectWrite and the rest to Fontations, and each has its own rules for a line's height, for
the units that follow a font and for an advance. Where a file says a thing in more than one place, each place has a
number of its own here, so that a length in Chrome tells which one it came from. Every glyph with ink is a plain box.
The seeds of the fuzz target that reads such files, native/test/loaded_font_fuzzer.cc, are the same files, and some with
a table that breaks a promise of its own.

    python -m tools.fonts loaded native/test/loaded_fonts native/test/loaded_font_corpus
"""

import io
import struct
import zlib
from collections.abc import Callable, Mapping
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from fontTools.colorLib.builder import buildCOLR
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.t2CharStringPen import T2CharStringPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont, newTable
from fontTools.ttLib.tables import otTables
from fontTools.ttLib.tables.BitmapGlyphMetrics import SmallGlyphMetrics
from fontTools.ttLib.tables.C_B_D_T_ import cbdt_bitmap_format_17
from fontTools.ttLib.tables.E_B_L_C_ import SbitLineMetrics, eblc_index_sub_table_1
from fontTools.ttLib.tables.E_B_L_C_ import Strike as BitmapStrike
from fontTools.ttLib.tables.sbixGlyph import Glyph as SbixGlyph
from fontTools.ttLib.tables.sbixStrike import Strike as SbixStrike
from fontTools.ttLib.tables.ttProgram import Program
from fontTools.ttLib.tables.TupleVariation import TupleVariation
from fontTools.varLib.builder import buildVarIdxMap
from fontTools.varLib.varStore import OnlineVarStoreBuilder

__all__ = ["AXES", "FONTS", "UNITS_PER_EM", "write_fonts", "write_seeds"]

UNITS_PER_EM = 1000

# 1970 in the seconds of a font's `head`, which count from 1904.
_CREATED = 2_082_844_800

type Box = tuple[int, int, int, int]
type Glyphs = Mapping[str, tuple[int, Box | None]]
type Deltas = Mapping[str, Mapping[str, int]]

# Each glyph's advance and the box that it draws. The tops and the whole heights of the letters differ from each other,
# as `ex` and `cap` may come from either.
_LATIN: Glyphs = {
    ".notdef": (540, (40, 0, 500, 690)),
    "space": (251, None),
    "H": (701, (63, -17, 642, 713)),
    "x": (503, (21, -31, 481, 487)),
    "O": (733, (43, -19, 690, 739)),
    "o": (557, (33, -41, 524, 507)),
    "zero": (611, (47, -13, 566, 697)),
    "a": (333, (29, -11, 301, 497)),
    "b": (347, (51, -7, 310, 721)),
    "c": (359, (37, -9, 322, 491)),
    "i": (367, (110, 0, 257, 683)),
    "s": (379, (35, -15, 344, 499)),
    "acutecomb": (0, (-190, 540, -60, 690)),
    "private": (0, None),
    "water": (997, (31, -90, 958, 851)),
}
_LATIN_CHARACTERS = {
    0x20: "space",
    0x30: "zero",
    0x48: "H",
    0x4F: "O",
    0x61: "a",
    0x62: "b",
    0x63: "c",
    0x69: "i",
    0x6F: "o",
    0x73: "s",
    0x78: "x",
    0x301: "acutecomb",
    0x6C34: "water",
    0xE000: "private",
}

# Punctuation as wide as an ideograph. `text-spacing-trim` goes by where the ink lies: the stops end just before the
# middle and the semicolon a little further from it, the brackets start just after it, and the colon stands a little
# more than a quarter from either side.
_WIDE: Glyphs = {
    **{name: _LATIN[name] for name in (".notdef", "space", "H", "x", "zero", "a")},
    "water": (1000, (31, -90, 958, 851)),
    "comma.wide": (1000, (60, -110, 497, 170)),
    "period.wide": (1000, (60, -20, 489, 190)),
    "comma.full": (1000, (70, -130, 481, 150)),
    "period.full": (1000, (70, -10, 473, 160)),
    "colon.full": (1000, (263, 80, 737, 690)),
    "semicolon.full": (1000, (120, -120, 451, 690)),
    "quotedblleft": (1000, (507, 420, 940, 800)),
    "quoteleft": (1000, (607, 420, 940, 800)),
    "quotedblright": (1000, (60, 420, 493, 800)),
    "quoteright": (1000, (60, 420, 393, 800)),
    "parenleft.full": (1000, (511, -130, 940, 870)),
    "parenright.full": (1000, (60, -130, 487, 870)),
    "parenleft.vert": (1000, (-10, -140, 1010, 359)),
    "parenright.vert": (1000, (-10, 401, 1010, 880)),
    "comma.vert": (1000, (560, 403, 940, 850)),
    "period.vert": (1000, (560, 411, 940, 850)),
}
_WIDE_CHARACTERS = {
    0x20: "space",
    0x30: "zero",
    0x48: "H",
    0x61: "a",
    0x78: "x",
    0x2018: "quoteleft",
    0x2019: "quoteright",
    0x201C: "quotedblleft",
    0x201D: "quotedblright",
    0x3001: "comma.wide",
    0x3002: "period.wide",
    0x6C34: "water",
    0xFF08: "parenleft.full",
    0xFF09: "parenright.full",
    0xFF0C: "comma.full",
    0xFF0E: "period.full",
    0xFF1A: "colon.full",
    0xFF1B: "semicolon.full",
}
_WIDE_RULES = """
languagesystem DFLT dflt;
@close = [comma.wide period.wide comma.full period.full semicolon.full quotedblright quoteright parenright.full];
@open = [quotedblleft quoteleft parenleft.full];
@close_vert = [comma.vert period.vert parenright.vert semicolon.full quotedblright quoteright];
@open_vert = [parenleft.vert quotedblleft quoteleft];
feature vert {
  sub comma.wide by comma.vert;
  sub period.wide by period.vert;
  sub comma.full by comma.vert;
  sub period.full by period.vert;
  sub parenleft.full by parenleft.vert;
  sub parenright.full by parenright.vert;
} vert;
feature halt {
  pos @close <0 0 -500 0>;
  pos @open <-500 0 -500 0>;
  pos colon.full <-250 0 -500 0>;
} halt;
feature vhal {
  pos @close_vert <0 0 0 -500>;
  pos @open_vert <0 500 0 -500>;
  pos colon.full <0 250 0 -500>;
} vhal;
"""
# How far the glyphs of that font reach from top to bottom, but for those as high as the em.
_WIDE_HEIGHTS = {"H": 913, "a": 887, "zero": 941}


@dataclass(frozen=True)
class _Heights:
    """What a font says of its lines and its letters, by the table that says it: up, down and between two lines."""

    hhea: tuple[int, int, int] = (890, 230, 33)
    typo: tuple[int, int, int] = (728, 210, 67)
    win: tuple[int, int] = (905, 212)
    x: int = 463
    cap: int = 671
    use_typo: bool = False


_HEIGHTS = _Heights()

# The least, the default and the greatest value of each axis. One glyph shows each axis's place: it is ten units wider
# for each hundredth of the way to the greatest value, or to the least where the default is the greatest.
AXES = {
    "wght": (400, 400, 700),
    "wdth": (75, 100, 100),
    "ital": (0, 0, 1),
    "slnt": (-12, 0, 0),
    "opsz": (8, 8, 72),
}
_SHOWS: Deltas = {
    "a": {"wght": 1000},
    "b": {"wdth": 1000},
    "i": {"ital": 1000},
    "s": {"slnt": 1000},
    "c": {"opsz": 1000},
    # Halfway to the greatest weight, each of these is wider or narrower by a whole number of units and a half.
    "H": {"wght": 51},
    "x": {"wght": 53},
    "O": {"wght": -51},
    "o": {"wght": -53},
    "zero": {"wght": 1},
    "space": {"wght": -1},
}
_METRICS = {"hasc": 107, "hdsc": -53, "hlgp": 31, "hcla": 113, "hcld": 59, "xhgt": 41, "cpht": 61}


def _box_pen(pen: Any, box: Box | None) -> Any:
    if box:
        left, bottom, right, top = box
        pen.moveTo((left, bottom))
        pen.lineTo((left, top))
        pen.lineTo((right, top))
        pen.lineTo((right, bottom))
        pen.closePath()
    return pen


def _charstrings(glyphs: Glyphs, *, version: int) -> dict[str, Any]:
    out = {}
    for name, (advance, box) in glyphs.items():
        pen = _box_pen(T2CharStringPen(advance if version == 1 else None, None, CFF2=version == 2), box)
        out[name] = pen.getCharString()
    return out


def _builder(
    style: str,
    glyphs: Glyphs = _LATIN,
    characters: Mapping[int, str] = _LATIN_CHARACTERS,
    heights: _Heights = _HEIGHTS,
    outlines: str | None = "glyf",
) -> FontBuilder:
    builder = FontBuilder(UNITS_PER_EM, isTTF=outlines in ("glyf", None))
    builder.setupGlyphOrder(list(glyphs))
    builder.setupCharacterMap(dict(characters))
    name = f"Mitto Loaded {style}"
    postscript = name.replace(" ", "")
    if outlines == "glyf":
        builder.setupGlyf({glyph: _box_pen(TTGlyphPen(None), box).glyph() for glyph, (_, box) in glyphs.items()})
    elif outlines == "CFF":
        builder.setupCFF(postscript, {"FullName": name}, _charstrings(glyphs, version=1), {})
    elif outlines == "CFF2":
        builder.setupCFF2(_charstrings(glyphs, version=2))
    builder.setupHorizontalMetrics({glyph: (advance, box[0] if box else 0) for glyph, (advance, box) in glyphs.items()})
    up, down, gap = heights.hhea
    builder.setupHorizontalHeader(ascent=up, descent=-down, lineGap=gap)
    builder.setupNameTable({"familyName": name, "styleName": "Regular", "fullName": name, "psName": postscript})
    up, down, gap = heights.typo
    builder.setupOS2(
        version=4,
        sTypoAscender=up,
        sTypoDescender=-down,
        sTypoLineGap=gap,
        usWinAscent=heights.win[0],
        usWinDescent=heights.win[1],
        sxHeight=heights.x,
        sCapHeight=heights.cap,
        # Neither a glyph's advance nor their mean.
        xAvgCharWidth=467,
        # Regular, and whether the lines go by the typographic heights.
        fsSelection=0x40 | (0x80 if heights.use_typo else 0),
        fsType=0,
    )
    builder.setupPost(keepGlyphNames=False)
    # The file is the same whenever it is made.
    builder.updateHead(created=_CREATED, modified=_CREATED)
    builder.font.recalcTimestamp = False
    return builder


def _plain() -> TTFont:
    return _builder("Plain").font


def _typo() -> TTFont:
    """The heights of its lines are the typographic ones. Its letters are other than the plain font's, and wider."""
    glyphs = {name: (advance + 40 if advance else 0, box) for name, (advance, box) in _LATIN.items()}
    return _builder("Typo", glyphs, heights=_Heights(x=431, cap=653, use_typo=True)).font


def _heights() -> TTFont:
    """A version of `OS/2` that has no place for the heights of the letters."""
    font = _builder("Heights").font
    font["OS/2"].version = 1
    return font


def _zeros() -> TTFont:
    """No heights in two of the three places for a line's, nor for the letters. Its licence forbids embedding."""
    font = _builder("Zeros", heights=_Heights(typo=(0, 0, 0), win=(0, 0), x=0, cap=0)).font
    font["OS/2"].fsType = 2
    return font


def _cff() -> TTFont:
    return _builder("CFF", outlines="CFF").font


def _instruct(font: TTFont) -> None:
    """Gives three letters instructions, which round where the box's left edge and the advance end."""
    instructions = ["SVTCA[1]", "PUSHB[ ]", "0 5", "MDAP[1]", "MDAP[1]", "IUP[1]"]
    for glyph in ("H", "x", "a"):
        program = Program()
        program.fromAssembly(instructions)
        font["glyf"][glyph].program = program
    maxp = font["maxp"]
    maxp.maxSizeOfInstructions = 16
    maxp.maxStackElements = 8
    maxp.maxZones = 2


def _hinted() -> TTFont:
    """Hints, and tables for small sizes that say other widths and heights than the outlines."""
    font = _builder("Hinted").font
    _instruct(font)
    # Instructions may change an advance, by a rounded size.
    font["head"].flags |= 0b11100
    sizes = range(8, 40)
    font["hdmx"] = hdmx = newTable("hdmx")
    hdmx.hdmx = {size: {name: size if advance else 0 for name, (advance, _) in _LATIN.items()} for size in sizes}
    font["LTSH"] = ltsh = newTable("LTSH")
    ltsh.yPels = dict.fromkeys(_LATIN, 60)
    font["VDMX"] = vdmx = newTable("VDMX")
    vdmx.version = 1
    vdmx.numRecs = vdmx.numRatios = 1
    vdmx.ratRanges = [{"bCharSet": 1, "xRatio": 0, "yStartRatio": 0, "yEndRatio": 0, "groupIndex": 0}]
    vdmx.groups = [{size: (2 * size, -size) for size in sizes}]
    font["gasp"] = gasp = newTable("gasp")
    gasp.version = 0
    gasp.gaspRange = {8: 2, 0xFFFF: 3}
    return font


def _supports(axis: str) -> dict[str, tuple[float, float, float]]:
    _, default, high = AXES[axis]
    return {axis: (0.0, 1.0, 1.0) if high > default else (-1.0, -1.0, 0.0)}


def _store(axes: list[str], deltas: Mapping[str, Mapping[str, int]]) -> tuple[Any, dict[str, int]]:
    """The store of variations that holds `deltas` for each name, and where in it each name's are."""
    builder = OnlineVarStoreBuilder(axes)
    builder.setSupports([{}, *(_supports(axis) for axis in axes)])
    places = {name: builder.storeDeltas([by_axis.get(axis, 0) for axis in axes]) for name, by_axis in deltas.items()}
    store = builder.finish()
    moved = store.optimize()
    return store, {name: moved[place] for name, place in places.items()}


def _add_metrics(font: TTFont, axes: list[str]) -> None:
    """The table that says how the font's heights change with its weight."""
    store, places = _store(axes, {tag: {"wght": delta} for tag, delta in _METRICS.items()})
    font["MVAR"] = newTable("MVAR")
    table = font["MVAR"].table = otTables.MVAR()
    table.Version = 0x00010000
    table.Reserved = 0
    table.ValueRecordSize = 8
    table.VarStore = store
    table.ValueRecord = []
    for tag, place in sorted(places.items()):
        record = otTables.MetricsValueRecord()
        record.ValueTag = tag
        record.VarIdx = place
        table.ValueRecord.append(record)
    table.ValueRecordCount = len(table.ValueRecord)


def _add_advances(font: TTFont, axes: list[str], deltas: Deltas) -> None:
    """The table that says how the advances change with the axes."""
    order = font.getGlyphOrder()
    store, places = _store(axes, {glyph: deltas.get(glyph, {}) for glyph in order})
    font["HVAR"] = newTable("HVAR")
    table = font["HVAR"].table = otTables.HVAR()
    table.Version = 0x00010000
    table.VarStore = store
    table.AdvWidthMap = buildVarIdxMap([places[glyph] for glyph in order], order)
    table.LsbMap = table.RsbMap = None


def _add_outlines(builder: FontBuilder, axes: list[str], deltas: Deltas) -> None:
    """The table that moves the points of the outlines. Here it moves only the point where the advance ends."""
    glyf = builder.font["glyf"]
    variations = {}
    for glyph, by_axis in deltas.items():
        points = [(0, 0)] * len(getattr(glyf[glyph], "coordinates", ()))
        variations[glyph] = [
            TupleVariation(_supports(axis), [*points, (0, 0), (by_axis[axis], 0), (0, 0), (0, 0)])
            for axis in axes
            if axis in by_axis
        ]
    builder.setupGvar(variations)


def _add_axes(builder: FontBuilder, axes: list[str]) -> None:
    builder.setupFvar([(axis, *AXES[axis], axis) for axis in axes], [])


def _of_axes(axes: list[str]) -> Deltas:
    return {
        glyph: {axis: delta for axis, delta in by_axis.items() if axis in axes}
        for glyph, by_axis in _SHOWS.items()
        if by_axis.keys() & set(axes)
    }


def _variable() -> TTFont:
    axes = list(AXES)
    builder = _builder("Variable")
    _add_axes(builder, axes)
    _add_outlines(builder, axes, _of_axes(axes))
    _add_advances(builder.font, axes, _of_axes(axes))
    _add_metrics(builder.font, axes)
    return builder.font


def _variable_plain() -> TTFont:
    """The advances change with the outlines alone, and no table says that the heights do."""
    axes = ["wght"]
    builder = _builder("Variable Plain")
    _add_axes(builder, axes)
    _add_outlines(builder, axes, _of_axes(axes))
    return builder.font


def _avar2(name: str = "Avar2") -> TTFont:
    """The weight moves the width too: the greatest weight takes it half the way to its least."""
    axes = ["wght", "wdth"]
    builder = _builder(name)
    _add_axes(builder, axes)
    _add_outlines(builder, axes, _of_axes(axes))
    _add_advances(builder.font, axes, _of_axes(axes))
    _add_metrics(builder.font, axes)
    store, places = _store(axes, {"wght": {"wght": 0}, "wdth": {"wght": -(1 << 13)}})
    avar = builder.font["avar"] = newTable("avar")
    avar.majorVersion, avar.minorVersion = 2, 0
    avar.segments = {axis: {-1.0: -1.0, 0.0: 0.0, 1.0: 1.0} for axis in axes}
    avar.table = otTables.avar()
    avar.table.Reserved = 0
    avar.table.VarStore = store
    avar.table.VarIdxMap = otTables.DeltaSetIndexMap()
    avar.table.VarIdxMap.mapping = [places[axis] for axis in axes]
    return builder.font


def _avar2_hinted() -> TTFont:
    """The engine that takes `avar2` has the instructions run, and hints a font without any by rules of its own."""
    font = _avar2("Avar2 Hinted")
    _instruct(font)
    return font


def _cff2() -> TTFont:
    axes = ["wght"]
    builder = _builder("CFF2", outlines="CFF2")
    _add_axes(builder, axes)
    _add_advances(builder.font, axes, _of_axes(axes))
    _add_metrics(builder.font, axes)
    return builder.font


def _with_colors(builder: FontBuilder, version: int, glyphs: dict[str, Any]) -> TTFont:
    builder.setupCPAL([[(0.0, 0.0, 1.0, 1.0)]])
    builder.font["COLR"] = buildCOLR(glyphs, version=version, glyphMap=builder.font.getReverseGlyphMap())
    return builder.font


def _colr0() -> TTFont:
    return _with_colors(_builder("COLR0"), 0, {"a": [("b", 0)], "water": [("water", 0)]})


def _colr1() -> TTFont:
    """Colours for two of its glyphs, and no heights of the letters, as `zeros` has none."""
    solid = {"Format": otTables.PaintFormat.PaintSolid, "PaletteIndex": 0, "Alpha": 1.0}

    def paint(glyph: str) -> dict[str, Any]:
        return {"Format": otTables.PaintFormat.PaintGlyph, "Glyph": glyph, "Paint": solid}

    builder = _builder("COLR1", heights=_Heights(x=0, cap=0))
    return _with_colors(builder, 1, {"a": paint("b"), "water": paint("water")})


def _png(width: int, height: int) -> bytes:
    """An opaque image in one color."""

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    # Not packed, as another version of zlib may pack it otherwise.
    rows = zlib.compress((b"\0" + b"\0\0\xff" * width) * height, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", rows) + chunk(b"IEND", b"")


# The sizes that the bitmaps are for, with the advances that they say. None is the glyph's own at that size.
_STRIKES = {20: {"H": 15, "x": 11, "a": 8}, 64: {"H": 43, "x": 30, "a": 23}}


def _cbdt() -> TTFont:
    """Bitmaps alone."""
    font = _builder("CBDT", outlines=None).font
    # Nothing works it out for a font without outlines.
    font["hhea"].advanceWidthMax = max(advance for advance, _ in _LATIN.values())
    order = font.getGlyphOrder()
    data, sizes = newTable("CBDT"), newTable("CBLC")
    data.version = sizes.version = 3.0
    data.strikeData, sizes.strikes = [], []
    for size, advances in _STRIKES.items():
        names = sorted(advances, key=order.index)
        strike = BitmapStrike()
        table = strike.bitmapSizeTable
        table.colorRef = 0
        table.startGlyphIndex, table.endGlyphIndex = order.index(names[0]), order.index(names[-1])
        table.ppemX = table.ppemY = size
        table.bitDepth, table.flags = 32, 1
        table.hori, table.vert = SbitLineMetrics(), SbitLineMetrics()
        for line in (table.hori, table.vert):
            line.ascender, line.descender, line.widthMax = size, -4, size
            line.caretSlopeNumerator = line.caretSlopeDenominator = line.caretOffset = 0
            line.minOriginSB = line.minAdvanceSB = line.maxBeforeBL = line.minAfterBL = line.pad1 = line.pad2 = 0
        glyphs = {}
        strike.indexSubTables = []
        for name in names:
            # Each of its own, as the glyphs between them have none.
            index = eblc_index_sub_table_1(b"", font)
            index.names = [name]
            index.firstGlyphIndex = index.lastGlyphIndex = order.index(name)
            index.indexFormat, index.imageFormat = 1, 17
            strike.indexSubTables.append(index)
            glyph = cbdt_bitmap_format_17(b"", font)
            glyph.metrics = SmallGlyphMetrics()
            glyph.metrics.height = glyph.metrics.width = glyph.metrics.BearingY = 4
            glyph.metrics.BearingX = 1
            glyph.metrics.Advance = advances[name]
            glyph.imageData = _png(4, 4)
            glyphs[name] = glyph
        data.strikeData.append(glyphs)
        sizes.strikes.append(strike)
    font["CBDT"], font["CBLC"] = data, sizes
    return font


def _sbix() -> TTFont:
    """Bitmaps, which say no advance of their own here, over outlines."""
    font = _builder("Sbix").font
    font["sbix"] = table = newTable("sbix")
    for size, advances in _STRIKES.items():
        strike = SbixStrike(ppem=size, resolution=72)
        strike.glyphs = {
            name: SbixGlyph(glyphName=name, graphicType="png ", imageData=_png(4, 4), originOffsetX=0, originOffsetY=0)
            for name in advances
        }
        table.strikes[size] = strike
    return font


def _cjk() -> TTFont:
    builder = _builder("CJK", _WIDE, _WIDE_CHARACTERS)
    builder.addOpenTypeFeatures(_WIDE_RULES)
    builder.setupVerticalMetrics(
        {name: (_WIDE_HEIGHTS.get(name, UNITS_PER_EM), 880 - box[3] if box else 0) for name, (_, box) in _WIDE.items()}
    )
    builder.setupVerticalHeader(ascent=500, descent=-500)
    return builder.font


def _vorg() -> TTFont:
    """The font for Han text with a `VORG`, for the fuzz target alone: Chrome was not asked about one."""
    font = _cjk()
    table: Any = newTable("VORG")
    table.majorVersion, table.minorVersion = 1, 0
    table.defaultVertOriginY = 880
    table.VOriginRecords = {"comma.vert": 850, "parenleft.vert": 400}
    table.numVertOriginYMetrics = len(table.VOriginRecords)
    font["VORG"] = table
    return font


FONTS: Mapping[str, Callable[[], TTFont]] = {
    "plain": _plain,
    "typo": _typo,
    "heights": _heights,
    "zeros": _zeros,
    "cff": _cff,
    "hinted": _hinted,
    "variable": _variable,
    "variable-plain": _variable_plain,
    "avar2": _avar2,
    "avar2-hinted": _avar2_hinted,
    "cff2": _cff2,
    "colr0": _colr0,
    "colr1": _colr1,
    "cbdt": _cbdt,
    "sbix": _sbix,
    "cjk": _cjk,
}


def write_fonts(out: Path) -> None:
    """Writes each font as its name's file into the folder `out`."""
    out.mkdir(parents=True, exist_ok=True)
    for name, make in FONTS.items():
        make().save(str(out / f"{name}.ttf"))


# Where 0xFFFF in a font's table is a count or an offset that leads past its end.
_BREAKS = (
    ("cjk", "GSUB", 58),  # The coverage of `vert`.
    ("cjk", "GPOS", 8),  # The list of lookups.
    ("cjk", "vhea", 34),  # How many advances `vmtx` has.
    ("variable", "HVAR", 28),  # The first set of deltas.
    ("variable", "HVAR", 254),  # How many glyphs the map has.
    ("variable", "MVAR", 8),  # How many values vary.
    ("avar2", "avar", 38),  # The map of the axes.
    ("avar2", "avar", 42),  # The deltas.
    ("cbdt", "CBLC", 10),  # The first strike's index.
    ("cbdt", "CBLC", 110),  # That index's images.
)


def _save(font: TTFont) -> bytes:
    file = io.BytesIO()
    font.save(file)
    return file.getvalue()


def _break(file: bytes, tag: str, offset: int) -> bytes:
    """The font file with 0xFFFF at a place of one of its tables."""
    reader: Any = TTFont(io.BytesIO(file)).reader
    start = reader.tables[tag].offset + offset
    return file[:start] + b"\xff\xff" + file[start + 2 :]


def write_seeds(out: Path) -> None:
    """Writes each seed of the fuzz target into the folder `out`: a byte that says how to shape text, and a file."""
    files = {name: _save(make()) for name, make in FONTS.items()}
    for name, tag, offset in _BREAKS:
        files[f"{name}-{tag}-{offset}"] = _break(files[name], tag, offset)
    vorg = _save(_vorg())
    files["vorg-VORG-6"] = _break(vorg, "VORG", 6)  # How many glyphs have an origin of their own.
    files["vorg"] = vorg  # The one that is shaped upright.

    out.mkdir(parents=True, exist_ok=True)
    for index, (name, file) in enumerate(files.items()):
        # On axes and with features, in each orientation and size in turn.
        (out / name).write_bytes(bytes([0x30 | index % 16]) + file)
