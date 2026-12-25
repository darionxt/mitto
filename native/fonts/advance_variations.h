// What a font's variations add to the advances of its glyphs, as the font's
// `HVAR` table says. HarfBuzz reads the table too, but rounds the change of a
// glyph that gets narrower by a unit and a half to two units, where Chrome's
// engines on Windows, DirectWrite and Fontations, take one.

#ifndef MITTO_FONTS_ADVANCE_VARIATIONS_H_
#define MITTO_FONTS_ADVANCE_VARIATIONS_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"
#include "mitto/fonts/font_face.h"

namespace mitto::fonts {

// How much of a change counts in each region of the font's axes that `table`,
// the font's `HVAR`, tells changes for. `place` has the font's place on each
// axis, by which 16384 is an axis's end. No glyph has a say in it, so that a
// font at one place needs it once.
std::vector<double> GetRegionShares(base::span<const uint8_t> table,
                                    base::span<const int> place);

// The change of a glyph's advance in whole units, a half up. `shares` are those
// of GetRegionShares() for the same table. What the table does not have or say
// changes nothing.
int32_t GetAdvanceVariation(base::span<const uint8_t> table,
                            base::span<const double> shares,
                            Glyph glyph);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_ADVANCE_VARIATIONS_H_
