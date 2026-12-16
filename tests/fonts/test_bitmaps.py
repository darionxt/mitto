"""Tests of which sizes of a face Chrome measures with GDI's widths, by Skia's rules."""

from typing import Any

from tools.fonts.bitmaps import gasp_range, gdi_advance, gdi_pixel_size, gdi_sizes, has_bitmap_strike, measures_with_gdi

_EBLC = 0x00020000


def _bitmaps(
    strikes: list[list[int]], gasp: list[list[int]] | None = None, scaled: list[list[int]] | None = None
) -> dict[str, Any]:
    return {
        "gasp": None if gasp is None else {"version": 1, "ranges": gasp},
        "strikes": strikes,
        "eblc_version": _EBLC,
        "scaled_strikes": scaled or [],
    }


def test_gasp_range_holds_the_size_between_the_last_range_and_its_own() -> None:
    gasp = {"version": 1, "ranges": [[8, 2], [17, 1], [65535, 3]]}
    assert gasp_range(gasp, 1) == (0, 8, 2)
    assert gasp_range(gasp, 8) == (0, 8, 2)
    assert gasp_range(gasp, 9) == (9, 17, 1)
    assert gasp_range(gasp, 18) == (18, 65535, 3)


def test_gasp_range_is_none_without_a_table_or_of_a_later_version() -> None:
    assert gasp_range(None, 12) is None
    assert gasp_range({"version": 2, "ranges": [[65535, 1]]}, 12) is None


def test_a_strike_counts_with_square_pixels_and_four_glyphs_or_more() -> None:
    assert has_bitmap_strike(_bitmaps([[12, 12, 1, 4, 1]]), 12, 12)
    assert not has_bitmap_strike(_bitmaps([[12, 12, 1, 3, 1]]), 12, 12)
    assert not has_bitmap_strike(_bitmaps([[12, 13, 1, 400, 1]]), 12, 13)
    assert not has_bitmap_strike(_bitmaps([[12, 12, 1, 400, 1]]), 13, 20)


def test_a_strike_counts_only_in_eblc_of_version_two() -> None:
    bitmaps = _bitmaps([[12, 12, 1, 400, 1]])
    bitmaps["eblc_version"] = 0x00030000
    assert not has_bitmap_strike(bitmaps, 12, 12)
    bitmaps["eblc_version"] = None
    assert not has_bitmap_strike(bitmaps, 12, 12)


def test_scaled_strikes_count_when_eblc_has_none_in_range() -> None:
    assert has_bitmap_strike(_bitmaps([[12, 12, 1, 400, 1]], scaled=[[20, 20, 12, 12]]), 20, 20)


def test_gdi_measures_at_the_whole_size_below_a_fractional_one() -> None:
    bitmaps = _bitmaps([[12, 12, 1, 400, 1]])
    assert measures_with_gdi(bitmaps, 12.0)
    assert measures_with_gdi(bitmaps, 12.984375)
    assert not measures_with_gdi(bitmaps, 13.0)
    assert not measures_with_gdi(bitmaps, 11.984375)


def test_gdi_widths_are_those_of_the_nearest_whole_size() -> None:
    assert [gdi_pixel_size(size) for size in (13.0, 13.484375, 13.5, 13.984375)] == [13, 13, 14, 14]


def test_a_gridfit_only_gasp_range_widens_the_sizes_a_strike_covers() -> None:
    assert measures_with_gdi(_bitmaps([[13, 13, 1, 400, 1]], gasp=[[20, 0x0001], [65535, 3]]), 15.0)
    assert not measures_with_gdi(_bitmaps([[13, 13, 1, 400, 1]], gasp=[[20, 0x0003], [65535, 3]]), 15.0)


def test_gdi_sizes_lists_the_strike_sizes_but_for_blocked_families() -> None:
    bitmaps = _bitmaps([[12, 12, 1, 400, 1], [16, 16, 1, 400, 1]])
    assert gdi_sizes(bitmaps, "SimSun") == [12, 16]
    assert gdi_sizes(bitmaps, "Calibri") == []
    assert gdi_sizes(bitmaps, "Courier New") == []


def test_a_width_between_whole_sizes_is_scaled_back_and_rounded() -> None:
    # MS Gothic's full width at 17 pixels is 18, and Windows Chrome measures 17 at 16.5.
    assert gdi_advance(18, 16.5, 256) == 17
    assert gdi_advance(9, 16.5, 256) == 9
    assert gdi_advance(18, 17.0, 256) == 18
