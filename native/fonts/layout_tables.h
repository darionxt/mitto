// A face's substitutions, its kerning and its marks as HarfBuzz reads them: as
// the tables of OpenType. The program holds only numbers of the Machine's fonts
// (docs/persona.md), so it makes these tables of them in memory.

#ifndef MITTO_FONTS_LAYOUT_TABLES_H_
#define MITTO_FONTS_LAYOUT_TABLES_H_

#include <stdint.h>

#include <vector>

#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

// The bytes of a face's table, such as `GPOS`, whose tag HarfBuzz gives as a
// number. Empty for a table that the face does not have or that is not made.
std::vector<uint8_t> MakeLayoutTable(const FontTable& table,
                                     const FaceNumbers& face,
                                     uint32_t tag);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_LAYOUT_TABLES_H_
