// The glyphs of a shaped text, by runs of one font each.

#ifndef MITTO_FONTS_SHAPE_RESULT_H_
#define MITTO_FONTS_SHAPE_RESULT_H_

#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/simple_font_data.h"

namespace mitto::fonts {

struct ShapedGlyph {
  Glyph glyph = 0;
  // In 1/65536 px, as HarfBuzz counts.
  int32_t advance = 0;
  // Where the text that it stands for starts, in UTF-16 code units.
  uint32_t cluster = 0;
};

struct ShapedRun {
  scoped_refptr<const SimpleFontData> font;
  // Where its text starts, and its length, in UTF-16 code units.
  uint32_t start = 0;
  uint32_t length = 0;
  std::vector<ShapedGlyph> glyphs;
};

class ShapeResult {
 public:
  explicit ShapeResult(std::vector<ShapedRun> runs);
  ShapeResult(ShapeResult&&);
  ShapeResult& operator=(ShapeResult&&);
  ~ShapeResult();

  const std::vector<ShapedRun>& runs() const { return runs_; }

  // In pixels, as canvas's measureText() gives it, and up to the next 1/64 px,
  // as layout takes it.
  float Width() const { return width_; }
  float SnappedWidth() const;

 private:
  std::vector<ShapedRun> runs_;
  float width_ = 0;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SHAPE_RESULT_H_
