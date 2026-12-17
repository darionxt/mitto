// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_state.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc

#include "mitto/style/style_resolver_state.h"

#include "mitto/css/css_color_values.h"
#include "mitto/style/font_size_style.h"

namespace mitto {

StyleResolverState::StyleResolverState(const Options& options)
    : options_(options),
      viewport_size_(options.viewport_size),
      builder_(options.initial_style,
               options.parent_style,
               options.shadow_boundary),
      font_builder_(builder_, options.font_cache, options.quirks_mode) {}

StyleResolverState::~StyleResolverState() = default;

const CssToLengthConversionData& StyleResolverState::LengthConversionData() {
  if (!conversion_data_) {
    conversion_data_.emplace(builder_, &parent_style(), root_style(),
                             viewport_size_, builder_.EffectiveZoom(),
                             length_conversion_flags_, &element());
    if (has_line_height_) {
      conversion_data_->SetLineHeights(
          {builder_.GetFontSizeStyle(), root_style()});
    }
  }
  return *conversion_data_;
}

CssToLengthConversionData StyleResolverState::FontSizeConversionData() {
  return UnzoomedLengthConversionData(parent_style().GetFontSizeStyle());
}

CssToLengthConversionData StyleResolverState::UnzoomedLengthConversionData() {
  return UnzoomedLengthConversionData(builder_.GetFontSizeStyle());
}

CssToLengthConversionData StyleResolverState::UnzoomedLengthConversionData(
    const FontSizeStyle& font) {
  return CssToLengthConversionData(
      builder_.GetWritingMode(), {font, root_style()},
      {parent_style().GetFontSizeStyle(), root_style()}, viewport_size_,
      /*zoom=*/1, length_conversion_flags_, &element());
}

void StyleResolverState::SetZoom(float zoom) {
  builder_.SetZoom(zoom);
  if (builder_.SetEffectiveZoom(parent_style().EffectiveZoom() * zoom)) {
    font_builder_.DidChangeEffectiveZoom();
  }
}

void StyleResolverState::SetWritingMode(WritingMode writing_mode) {
  if (builder_.GetWritingMode() != writing_mode) {
    builder_.SetWritingMode(writing_mode);
    InvalidateLengthConversionData();
  }
}

void StyleResolverState::UpdateFont() {
  font_builder_.CreateFont(parent_style());
  InvalidateLengthConversionData();
}

void StyleResolverState::UpdateLineHeight() {
  has_line_height_ = true;
  InvalidateLengthConversionData();
}

void StyleResolverState::SubtractScrollbarsFromViewport() {
  const int thickness =
      builder_.ScrollbarWidth() == EScrollbarWidth::kThin
          ? options_.scrollbar_thickness.thin
          : options_.scrollbar_thickness.normal;
  if (thickness == 0 || builder_.ScrollbarWidth() == EScrollbarWidth::kNone) {
    return;
  }
  gfx::Size scrollbars;
  if (builder_.OverflowX() == EOverflow::kScroll) {
    scrollbars.set_height(thickness);
  }
  if (builder_.OverflowY() == EOverflow::kScroll) {
    scrollbars.set_width(thickness);
  }
  if (const unsigned gutter = builder_.ScrollbarGutter();
      gutter != kScrollbarGutterAuto) {
    const int gutters =
        gutter & kScrollbarGutterBothEdges ? thickness * 2 : thickness;
    if (IsHorizontalWritingMode(builder_.GetWritingMode())) {
      scrollbars.set_width(gutters);
    } else {
      scrollbars.set_height(gutters);
    }
  }
  builder_.SetUnconditionalScrollbarSize(scrollbars);

  viewport_size_.Subtract(scrollbars);
  InvalidateLengthConversionData();
}

const CssValue& StyleResolverState::ResolveLightDarkPair(
    const CssValue& value) const {
  const CssValue* resolved = &value;
  while (const auto* const pair =
             DynamicTo<CssLightDarkValuePair>(resolved)) {
    resolved = builder_.DarkColorScheme() ? &pair->Dark() : &pair->Light();
  }
  return *resolved;
}

}  // namespace mitto
