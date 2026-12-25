// A face in its own units, as text is shaped and measured with it: which
// characters it has and how wide their glyphs are. It is one of the Machine's
// or one that a page has loaded.

#ifndef MITTO_FONTS_FONT_FACE_H_
#define MITTO_FONTS_FONT_FACE_H_

#include <stdint.h>

#include <optional>

#include "base/memory/ref_counted.h"

namespace mitto::fonts {

class LoadedFace;
class MachineFace;

// A glyph by the number that make_font_data.py gives it, or that the font's
// file has for it, and the one that stands for a character that the face has no
// glyph for.
using Glyph = uint16_t;
inline constexpr Glyph kMissingGlyph = 0;

// The typographic ascent and descent of a face in its units. The descent is
// negative below the baseline.
struct TypoHeights {
  int32_t ascent = 0;
  int32_t descent = 0;
};

// Where a glyph's ink is in pixels, from its origin to the right and downwards.
struct GlyphBounds {
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
};

// The styles that Blink draws a font's glyphs in itself, as the font has no
// face for them.
struct SyntheticStyle {
  bool is_bold = false;
  bool is_slanted = false;
};

class FontFace : public base::RefCounted<FontFace> {
 public:
  FontFace(const FontFace&) = delete;
  FontFace& operator=(const FontFace&) = delete;

  // Which of the two kinds the face is of. The other one gives null.
  virtual const MachineFace* AsMachineFace() const;
  virtual const LoadedFace* AsLoadedFace() const;

  // What no other face has: the number of a face of the Machine's in its table,
  // and one past all of these for a loaded one.
  uint32_t index() const { return index_; }

  int32_t units_per_em() const { return units_per_em_; }

  // How many glyphs the face has.
  uint32_t glyphs() const { return glyphs_; }

  // Whether the face draws emoji in colour, which is what Blink asks of its
  // tables.
  virtual bool HasColorGlyphs() const = 0;

  // The glyph of a character, or nullopt if the face has none.
  virtual std::optional<Glyph> GlyphForCharacter(uint32_t character) const = 0;

  // The advance that the face has for a glyph. HarfBuzz makes a mark's 0.
  virtual int32_t GetAdvance(Glyph glyph) const = 0;

  // `OS/2`'s, as the file has them before any variation, or zeros if it has
  // none.
  virtual TypoHeights GetTypoHeights() const = 0;

 protected:
  FontFace(uint32_t index, int32_t units_per_em, uint32_t glyphs);
  virtual ~FontFace();

 private:
  friend class base::RefCounted<FontFace>;

  const uint32_t index_;
  const int32_t units_per_em_;
  const uint32_t glyphs_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FACE_H_
