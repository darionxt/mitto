// A face of the Machine in its own units: which characters it has, how wide
// their glyphs are, and how its kerning and its ligatures change a run of them.

#ifndef MITTO_FONTS_FONT_FACE_H_
#define MITTO_FONTS_FONT_FACE_H_

#include <stdint.h>

#include <optional>
#include <string_view>
#include <vector>

#include "base/memory/raw_ref.h"
#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

// A glyph by the character that it draws, or by a number from 0x110000 on if
// no character has it, such as a ligature's.
using Glyph = uint32_t;

// A glyph of a run, with its advance in the face's units.
struct RunGlyph {
  Glyph glyph = 0;
  int32_t advance = 0;
  bool is_mark = false;
  // Whether nothing is drawn of it, as of a joiner, unless a ligature takes it,
  // and whether ligatures take the glyphs around it as if it were not there.
  bool is_hidden = false;
  bool is_optional = false;
  // Whether it is punctuation that gives up half of its width.
  bool is_trimmed = false;
  // The first of the characters that it stands for, and their number, as the
  // caller counts them.
  uint32_t cluster = 0;
  uint32_t cluster_length = 0;
};

class FontFace {
 public:
  // A face of `table`, or a named instance of one, which outlives this.
  FontFace(const FontTable& table, uint32_t face);

  const FontTable& table() const { return *table_; }
  uint32_t index() const { return index_; }
  const FaceNumbers& numbers() const { return numbers_; }

  // The glyph of a character, or nullopt if the face has none. A symbol font
  // has its characters in the private area too, from U+F000 on.
  std::optional<Glyph> GlyphForCharacter(uint32_t character) const;

  // The advance of a glyph that GlyphForCharacter() gives, 0 for a mark, which
  // HarfBuzz makes as narrow.
  int32_t GetAdvance(Glyph glyph) const;
  bool IsMark(Glyph glyph) const;

  // The `halt` feature, by which full-width punctuation takes half of its
  // width: whether the face has it, and whether it has `chws` too, with which
  // it does so by itself.
  bool has_half_widths() const { return numbers_.trim != 0; }
  bool has_contextual_half_widths() const;

  // Where the ink of a full-width mark is in its advance, of those marks that
  // HanKerning asks for. make_font_data.py's `INK` has the same order.
  enum class Ink : uint32_t { kOther, kOpen, kMiddle, kClose };
  Ink GetInk(uint32_t character) const;

  // What `halt` adds to a glyph's advance.
  int32_t GetHalfWidthChange(Glyph glyph) const;

  // Puts the face's ligatures and single substitutions in the place of the
  // glyphs that they take, for a script of OpenType's, such as "latn".
  void Substitute(std::vector<RunGlyph>& run, std::string_view script) const;

  // The changes that the kerning makes to the advances of a run, one after the
  // other for each glyph that has any: HarfBuzz scales and rounds each.
  struct Adjustment {
    uint32_t index;
    int32_t value;
  };
  std::vector<Adjustment> GetKerning(const std::vector<RunGlyph>& run,
                                     std::string_view script) const;

 private:
  struct PairValue {
    int32_t first;
    int32_t second;
    // Whether the next pair starts after the second glyph, not at it.
    bool skips_second;
  };
  struct Script {
    uint32_t tag;
    TableList lookups;
  };

  // The lookups of a script, or of what OpenType has for any other.
  std::optional<TableList> FindScript(TableList scripts,
                                      std::string_view script) const;
  std::optional<PairValue> FindPair(uint32_t lookup,
                                    Glyph first,
                                    Glyph second) const;
  void AddKerning(const std::vector<RunGlyph>& run,
                  uint32_t lookup,
                  bool ignore_marks,
                  std::vector<Adjustment>& out) const;

  const raw_ref<const FontTable> table_;
  const uint32_t index_;
  const FaceNumbers numbers_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FACE_H_
