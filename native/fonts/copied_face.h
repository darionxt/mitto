// A face as the caller's own copy of its font file has it. HarfBuzz reads the
// file's own tables there, so that a text is shaped by all of the font's rules.
// The glyphs have the file's numbers, and only the rest of this module goes by
// the numbers of the Machine's table.

#ifndef MITTO_FONTS_COPIED_FACE_H_
#define MITTO_FONTS_COPIED_FACE_H_

#include <hb.h>
#include <stdint.h>

#include <hb-cplusplus.hh>
#include <memory>
#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_tables.h"

namespace mitto::fonts {

class MachineFace;

class CopiedFace {
 public:
  // `tables` outlive the face. Null if they do not say all that a text is
  // measured by: how wide the glyphs of a variable font's instance are.
  static std::unique_ptr<const CopiedFace> Create(const MachineFace& face,
                                                  const FontTables& tables);

  CopiedFace(const CopiedFace&) = delete;
  CopiedFace& operator=(const CopiedFace&) = delete;

  ~CopiedFace();

  // The face, or the instance, in its own units, with HarfBuzz's functions.
  hb_font_t* font() const { return font_.get(); }

  // The glyph of a character, and the one that the font has for a character and
  // a variation selector after it.
  std::optional<Glyph> GlyphForCharacter(uint32_t character) const;
  std::optional<Glyph> GlyphForSequence(uint32_t character,
                                        uint32_t selector) const;

  // The table's number of a glyph, or nullopt if no character has the glyph.
  std::optional<Glyph> GlyphInTable(hb_codepoint_t glyph) const;

  // A glyph's advance in the face's units, 0 for a glyph that it does not have.
  int32_t GetAdvance(hb_codepoint_t glyph) const;

  // The glyphs' advances from top to bottom, as LoadAdvanceHeights() gives
  // them.
  base::span<const uint16_t> advance_heights() const {
    return advance_heights_;
  }

 private:
  CopiedFace(const MachineFace& face,
             const FontTables& tables,
             hb::unique_ptr<hb_font_t> font);

  const hb::unique_ptr<hb_font_t> font_;
  // By the file's number of a glyph. kMissingGlyph stands for nullopt.
  std::vector<Glyph> in_table_;
  const std::vector<uint16_t> advance_heights_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_COPIED_FACE_H_
