// What a font's variations add to the advances of its glyphs, as the font's
// `HVAR` table says. HarfBuzz reads the table too, but rounds the change of a
// glyph that gets narrower by a unit and a half to two units, where Chrome's
// engines on Windows, DirectWrite and Fontations, take one.

#ifndef MITTO_FONTS_ADVANCE_VARIATIONS_H_
#define MITTO_FONTS_ADVANCE_VARIATIONS_H_

#include <stdint.h>

#include "base/containers/span.h"
#include "mitto/fonts/font_face.h"

namespace mitto::fonts {

// The change of a glyph's advance in whole units, a half up. `table` is the
// font's `HVAR`, and `place` has the font's place on each of its axes, by which
// 16384 is an axis's end. What the table does not have or say changes nothing.
int32_t GetAdvanceVariation(base::span<const uint8_t> table,
                            base::span<const int> place,
                            Glyph glyph);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_ADVANCE_VARIATIONS_H_
