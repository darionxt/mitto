#include "mitto/fonts/shape_result.h"

#include <cmath>
#include <utility>

namespace mitto::fonts {

ShapeResult::ShapeResult(std::vector<ShapedRun> runs) : runs_(std::move(runs)) {
  int64_t total = 0;
  for (const ShapedRun& run : runs_) {
    for (const ShapedGlyph& glyph : run.glyphs) {
      total += glyph.advance;
    }
  }
  width_ = static_cast<float>(static_cast<double>(total) / 65536);
}

ShapeResult::ShapeResult(ShapeResult&&) = default;
ShapeResult& ShapeResult::operator=(ShapeResult&&) = default;
ShapeResult::~ShapeResult() = default;

float ShapeResult::SnappedWidth() const {
  return std::ceil(width_ * 64) / 64;
}

}  // namespace mitto::fonts
