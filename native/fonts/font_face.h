// A face of the Machine in its own units: which characters it has, how wide
// their glyphs are, and the tables that HarfBuzz shapes text with.

#ifndef MITTO_FONTS_FONT_FACE_H_
#define MITTO_FONTS_FONT_FACE_H_

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on
#include <stdint.h>

#include <memory>
#include <optional>

#include "base/functional/function_ref.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_copies.h"
#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

class CopiedFace;

// A glyph by the number that make_font_data.py gives it, and the one that
// stands for a character that the face has no glyph for.
using Glyph = uint16_t;
inline constexpr Glyph kMissingGlyph = 0;

class FontFace : public base::RefCounted<FontFace> {
 public:
  // A face of `table`, or a named instance of one, which outlives this. The
  // caller's copies may be null.
  FontFace(const FontTable& table,
           uint32_t face,
           scoped_refptr<FontCopies> copies);

  FontFace(const FontFace&) = delete;
  FontFace& operator=(const FontFace&) = delete;

  const FontTable& table() const { return *table_; }
  uint32_t index() const { return index_; }
  const FaceNumbers& numbers() const { return numbers_; }

  // The named instance at `index` of this variable font.
  scoped_refptr<const FontFace> GetInstance(uint32_t index) const;

  // Whether the face draws emoji in colour, which is what Blink asks of its
  // tables.
  bool HasColorGlyphs() const { return index_ == table_->emoji_face(); }

  // The glyph of a character, or nullopt if the face has none. A symbol font
  // has its characters in the private area too, from U+F000 on.
  std::optional<Glyph> GlyphForCharacter(uint32_t character) const;

  // Calls `function` with each character that the face has and its glyph.
  void ForEachCharacter(
      base::FunctionRef<void(uint32_t, Glyph)> function) const;

  // Whether a character has the glyph. It is otherwise one that only a
  // substitution draws, or the missing one.
  bool IsOfCharacter(Glyph glyph) const {
    return glyph != kMissingGlyph && glyph <= numbers_.characters;
  }

  // The advance that the face has for a glyph. HarfBuzz makes a mark's 0.
  int32_t GetAdvance(Glyph glyph) const;

  // The `halt` feature, by which full-width punctuation takes half of its
  // width: whether the face has it, and whether it has `chws` too, with which
  // it does so by itself. In upright vertical text, which `is_horizontal` is
  // false for, they are `vhal` and `vchw`.
  bool has_half_widths(bool is_horizontal) const {
    return trim(is_horizontal) != 0;
  }
  bool has_contextual_half_widths(bool is_horizontal) const;

  // Where the ink of a full-width mark is in its advance, of those marks that
  // HanKerning asks for. make_font_data.py's `INK` has the same order.
  enum class Ink : uint32_t { kOther, kOpen, kMiddle, kClose };
  Ink GetInk(uint32_t character, bool is_horizontal) const;

  // The face for HarfBuzz, which asks it for the tables of layout_tables.h. It
  // is made at the first call.
  hb_face_t* GetHarfBuzzFace() const;

  // The face as the caller's copy of its file has it, with the rules that the
  // table lacks, or null if there is none. A text is shaped with it, while
  // everything else goes by the table. It is asked for at the first call.
  const CopiedFace* GetCopy() const;

 private:
  friend class base::RefCounted<FontFace>;

  ~FontFace();

  // Which characters of a page the face has, or nullopt if none.
  std::optional<NumberSet> CharactersOfPage(uint32_t page) const;

  // The offset of the direction's `TrimNumbers`, or 0 if there are none.
  uint32_t trim(bool is_horizontal) const {
    return is_horizontal ? numbers_.trim : numbers_.vertical_trim;
  }

  const raw_ref<const FontTable> table_;
  const uint32_t index_;
  const FaceNumbers numbers_;
  const scoped_refptr<FontCopies> copies_;
  mutable hb::unique_ptr<hb_face_t> harfbuzz_face_;
  mutable std::optional<std::unique_ptr<const CopiedFace>> copy_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FACE_H_
