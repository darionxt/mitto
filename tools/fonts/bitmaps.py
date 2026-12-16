# Copyright 2011 Google Inc.
# Use of this source code is governed by a BSD-style license that can be
# found in the file third_party/skia/LICENSE of Chromium's source tree.
#
# Copyright 2017 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""Which sizes of a face Windows Chrome measures with GDI's widths, by the rules of Skia's DirectWrite scaler.

Skia measures in DirectWrite's natural mode, with the face's design advances, except where a face with a bi-level
bitmap strike asks for GDI's: `SkScalerContext_DW`'s constructor, with `get_gasp_range()`, `is_gridfit_only()` and
`has_bitmap_strike()` in third_party/skia/src/ports/SkScalerContext_win_dw.cpp. Blink asks for embedded bitmaps unless
the family is on its block-list, in third_party/blink/renderer/platform/fonts/bitmap_glyphs_block_list.cc.
"""

# Upstream: third_party/skia/src/ports/SkScalerContext_win_dw.cpp
# Upstream: third_party/blink/renderer/platform/fonts/bitmap_glyphs_block_list.cc

import math
from collections.abc import Mapping, Sequence
from typing import Any

# Blink's BitmapGlyphsBlockList: families whose bitmaps Chrome turns off, so that they measure in the natural mode.
BITMAP_BLOCK_LIST = ("Calibri", "Courier New")

_GASP_GRIDFIT = 0x0001
_EBLC_VERSION = 0x00020000
_MAX_PPEM = 0xFFFF


def gasp_range(gasp: Mapping[str, Any] | None, size: int) -> tuple[int, int, int] | None:
    """The gasp range that holds `size`, as (min, max, flags), or None, as `get_gasp_range()` finds it."""
    if gasp is None or gasp["version"] not in (0, 1):
        return None
    lowest = -1
    for highest, flags in gasp["ranges"]:
        if lowest < size <= highest:
            return lowest + 1, highest, flags
        lowest = highest
    return None


def has_bitmap_strike(bitmaps: Mapping[str, Any], low: int, high: int) -> bool:
    """Whether EBLC, or else EBSC, has a strike of square pixels in [low, high], as `has_bitmap_strike()` asks."""
    if bitmaps["eblc_version"] != _EBLC_VERSION:
        return False
    strikes: Sequence[Sequence[int]] = bitmaps["strikes"]
    for ppem_x, ppem_y, first, last, _depth in strikes:
        if ppem_x == ppem_y and low <= ppem_x <= high and last >= first + 3:
            return True
    return any(x == y and low <= x <= high for x, y, _sx, _sy in bitmaps["scaled_strikes"])


def measures_with_gdi(bitmaps: Mapping[str, Any], gdi_text_size: float) -> bool:
    """Whether Skia measures at `gdi_text_size`, the device size rounded to 1/64, in GDI's classic mode.

    Only for a face that Chrome asks embedded bitmaps of, which is every face whose family is not on the block-list.
    """
    ppem = int(gdi_text_size)
    low, high = ppem, ppem
    found = gasp_range(bitmaps["gasp"], ppem)
    if found is not None and found[2] == _GASP_GRIDFIT:
        low, high = found[0], found[1]
    return has_bitmap_strike(bitmaps, low, high)


def gdi_pixel_size(gdi_text_size: float) -> int:
    """The whole size whose GDI widths DirectWrite gives at `gdi_text_size`: the nearest one, and the higher of two.

    Skia looks for a strike at the size rounded down, so at 13.5 a strike of 13 pixels gives the widths of 14.
    """
    return math.floor(gdi_text_size + 0.5)


def gdi_advance(width: int, gdi_text_size: float, units_per_em: int) -> int:
    """Chrome's advance in pixels at `gdi_text_size` of a glyph `width` pixels wide at the whole size it measures at.

    DirectWrite gives that width in design units of the whole size, and Skia scales them to its own size and rounds:
    an 18 pixel glyph at 17 is 17 pixels wide at 16.5.
    """
    return pixels_of(units_of(width, gdi_pixel_size(gdi_text_size), units_per_em), gdi_text_size, units_per_em)


def units_of(width: int, size: int, units_per_em: int) -> int:
    """`width` pixels at `size` in design units, as DirectWrite gives a width of its GDI mode."""
    return math.floor(width * units_per_em / size + 0.5)


def pixels_of(units: int, size: float, units_per_em: int) -> int:
    """`units` at `size` in whole pixels, as Skia rounds a width of DirectWrite's GDI mode."""
    return math.floor(size * units / units_per_em + 0.5)


def gdi_sizes(bitmaps: Mapping[str, Any], family: str, highest: int = 255) -> list[int]:
    """The whole sizes from 1 to `highest` at which Chrome measures the face with GDI's widths."""
    if family in BITMAP_BLOCK_LIST:
        return []
    return [ppem for ppem in range(1, min(highest, _MAX_PPEM) + 1) if measures_with_gdi(bitmaps, ppem)]
