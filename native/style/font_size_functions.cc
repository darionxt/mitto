// Upstream: third_party/blink/renderer/core/css/font_size_functions.cc
// Upstream: third_party/blink/renderer/platform/fonts/simple_font_data.cc

#include "mitto/style/font_size_functions.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "base/check_op.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

// The least size in pixels that Chrome's settings let a size go down to that
// is a multiple of another one.
constexpr float kMinimumLogicalFontSize = 6;

}  // namespace

std::optional<uint8_t> FontSizeKeyword(CssValueId id) {
  if (id == CssValueId::kWebkitXxxLarge) {
    id = CssValueId::kXxxLarge;
  }
  if (id < CssValueId::kXxSmall || id > CssValueId::kXxxLarge) {
    return std::nullopt;
  }
  return static_cast<uint8_t>(static_cast<int>(id) -
                              static_cast<int>(CssValueId::kXxSmall) + 1);
}

float FontSizeForKeyword(uint8_t keyword, bool is_monospace, bool quirks_mode) {
  // The rows of Blink's tables for the two sizes that Chrome's settings have.
  static constexpr int kSizes[] = {9, 10, 13, 16, 18, 24, 32, 48};
  static constexpr int kFixedSizes[] = {9, 10, 12, 13, 16, 20, 26, 39};
  static constexpr int kQuirksFixedSizes[] = {9, 9, 10, 13, 16, 20, 26, 40};
  CHECK_GE(keyword, 1);
  CHECK_LE(keyword, 8);
  const auto& sizes = !is_monospace ? kSizes
                      : quirks_mode ? kQuirksFixedSizes
                                    : kFixedSizes;
  return static_cast<float>(sizes[keyword - 1]);
}

float ComputedFontSize(float specified_size,
                       float zoom,
                       bool is_absolute_size) {
  // A text with a size of zero is hidden, and stays so.
  if (std::abs(specified_size) < std::numeric_limits<float>::epsilon()) {
    return 0;
  }
  if (!is_absolute_size) {
    specified_size = std::max(specified_size, kMinimumLogicalFontSize);
  }
  return std::min(kMaximumAllowedFontSize, specified_size * zoom);
}

std::optional<float> FontAspectValue(
    const fonts::SimpleFontData& font,
    StyleFontDescription::SizeAdjust::Metric metric) {
  using Metric = StyleFontDescription::SizeAdjust::Metric;
  const float font_size = font.platform_data().size();
  if (font_size == 0) {
    return std::nullopt;
  }
  const fonts::FontMetrics& metrics = font.metrics();
  // A metric that the font does not have counts as the font's size.
  std::optional<float> size;
  switch (metric) {
    case Metric::kExHeight:
      if (metrics.has_x_height) {
        size = metrics.x_height;
      }
      break;
    case Metric::kCapHeight:
      if (metrics.cap_height > 0) {
        size = metrics.cap_height;
      }
      break;
    case Metric::kChWidth:
      size = font.WidthForCharacter('0');
      break;
    case Metric::kIcWidth:
      size = font.WidthForCharacter(0x6C34);
      break;
    case Metric::kIcHeight:
      // This needs the metrics of vertical text, which no font here has read.
      break;
  }
  const float aspect = size ? *size / font_size : 1.0f;
  return aspect == 0 ? std::nullopt : std::optional(aspect);
}

}  // namespace mitto
