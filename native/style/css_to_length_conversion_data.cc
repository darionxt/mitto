// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/style/css_to_length_conversion_data.h"

#include <algorithm>
#include <limits>
#include <utility>

#include "base/notreached.h"
#include "mitto/css/css_anchor_query.h"
#include "mitto/css/css_random_key.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/anchor_evaluator.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// The units below are nothing without a font, which only the initial value of
// a registered custom property is without. Blink has that for em, rem, lh and
// rlh, and crashes for the units of glyphs.

const fonts::SimpleFontData& PrimaryFont(const FontSizeStyle& style) {
  return style.font->GetFont().PrimaryFont();
}

float Em(const FontSizeStyle& style, float zoom) {
  return style.font ? style.SpecifiedFontSize() * zoom : 0;
}

// `size` is one of the font's, which has the font's zoom in it.
float Rezoom(float size, const FontSizeStyle& style, float zoom) {
  return size / style.effective_zoom * zoom;
}

float Ex(const FontSizeStyle& style, float zoom) {
  if (!style.font) {
    return 0;
  }
  const fonts::FontMetrics& metrics = PrimaryFont(style).metrics();
  if (!metrics.has_x_height) {
    // Without the zoom, as Blink has it.
    return style.SpecifiedFontSize() / 2.0f;
  }
  return Rezoom(metrics.x_height, style, zoom);
}

float Ch(const FontSizeStyle& style, float zoom) {
  return style.font ? Rezoom(style.font->GetFont().ZeroWidth(), style, zoom)
                    : 0;
}

float Ic(const FontSizeStyle& style, float zoom) {
  if (!style.font) {
    return 0;
  }
  // The first font for U+6C34, whose advance is from top to bottom in upright
  // vertical text.
  const std::optional<float> full_width =
      style.font->GetFont().PrimaryFontWithCjkWater().IdeographicInlineSize();
  return full_width ? Rezoom(*full_width, style, zoom) : Em(style, zoom);
}

float Cap(const FontSizeStyle& style, float zoom) {
  return style.font
             ? Rezoom(PrimaryFont(style).metrics().cap_height, style, zoom)
             : 0;
}

float Lh(const FontSizeStyle& style, float zoom) {
  return style.font ? Rezoom(style.ComputedLineHeight(), style, zoom) : 0;
}

}  // namespace

void CssToLengthConversionData::ViewportSize::Subtract(
    const gfx::Size& scrollbars) {
  large_width -= scrollbars.width();
  large_height -= scrollbars.height();
  small_width -= scrollbars.width();
  small_height -= scrollbars.height();
  dynamic_width -= scrollbars.width();
  dynamic_height -= scrollbars.height();
}

CssToLengthConversionData::FontSizes::FontSizes(const FontSizeStyle& style,
                                                const ComputedStyle* root_style)
    : FontSizes(style, root_style ? root_style->GetFontSizeStyle() : style) {}

CssToLengthConversionData::FontSizes::FontSizes(const FontSizeStyle& style,
                                                const FontSizeStyle& root_style)
    : style(style), root_style(root_style) {}

CssToLengthConversionData::FontSizes::FontSizes(const FontSizes&) = default;
CssToLengthConversionData::FontSizes&
CssToLengthConversionData::FontSizes::operator=(const FontSizes&) = default;
CssToLengthConversionData::FontSizes::~FontSizes() = default;

CssToLengthConversionData::AnchorData::AnchorData(
    AnchorEvaluator& evaluator,
    DefaultAnchorData default_anchor,
    const std::optional<PositionAreaOffsets>& area)
    : evaluator(&evaluator),
      default_anchor(std::move(default_anchor)),
      area(area) {}
CssToLengthConversionData::AnchorData::AnchorData(const AnchorData&) = default;
CssToLengthConversionData::AnchorData&
CssToLengthConversionData::AnchorData::operator=(const AnchorData&) = default;
CssToLengthConversionData::AnchorData::~AnchorData() = default;

CssToLengthConversionData::CssToLengthConversionData(
    WritingMode writing_mode,
    const FontSizes& font_sizes,
    const FontSizes& line_heights,
    const ViewportSize& viewport_size,
    float zoom,
    Flags& flags,
    const ElementContext* element)
    : CssLengthResolver(
          std::max(zoom, std::numeric_limits<float>::denorm_min())),
      writing_mode_(writing_mode),
      font_sizes_(font_sizes),
      line_heights_(line_heights),
      viewport_size_(viewport_size),
      flags_(&flags),
      element_(element) {}

CssToLengthConversionData::CssToLengthConversionData(
    const ComputedStyleGetters& element_style,
    const ComputedStyle* parent_style,
    const ComputedStyle* root_style,
    const ViewportSize& viewport_size,
    float zoom,
    Flags& flags,
    const ElementContext* element)
    : CssToLengthConversionData(
          element_style.GetWritingMode(),
          FontSizes(element_style.GetFontSizeStyle(), root_style),
          FontSizes(parent_style ? parent_style->GetFontSizeStyle()
                                 : element_style.GetFontSizeStyle(),
                    root_style),
          viewport_size,
          zoom,
          flags,
          element) {}

CssToLengthConversionData::CssToLengthConversionData(
    const CssToLengthConversionData&) = default;
CssToLengthConversionData& CssToLengthConversionData::operator=(
    const CssToLengthConversionData&) = default;
CssToLengthConversionData::~CssToLengthConversionData() = default;

void CssToLengthConversionData::SetAnchorData(AnchorData data) {
  anchor_data_ = std::move(data);
}

CssToLengthConversionData CssToLengthConversionData::CopyWithAdjustedZoom(
    float new_zoom) const {
  CssToLengthConversionData copy(writing_mode_, font_sizes_, line_heights_,
                                 viewport_size_, new_zoom, *flags_, element_);
  copy.anchor_data_ = anchor_data_;
  copy.SetValueTree(value_tree_);
  return copy;
}

std::optional<double> CssToLengthConversionData::SiblingIndex() const {
  SetFlag(kSiblingRelative);
  return element_ ? std::optional(element_->SiblingIndex(value_tree_))
                  : std::nullopt;
}

std::optional<double> CssToLengthConversionData::SiblingCount() const {
  SetFlag(kSiblingRelative);
  return element_ ? std::optional(element_->SiblingCount(value_tree_))
                  : std::nullopt;
}

std::optional<double> CssToLengthConversionData::RandomBaseValue(
    const CssRandomKey& key) const {
  if (key.IsElementScoped()) {
    SetFlag(kElementDependentRandom);
  }
  return element_ ? std::optional(element_->RandomBaseValue(key))
                  : std::nullopt;
}

std::optional<double> CssToLengthConversionData::EvaluateAnchor(
    const CssAnchorQuery& query,
    float percentage) const {
  SetFlag(kAnchorRelative);
  SetFlag(query.anchor_specifier ? kTreeScopedReference
                                 : kDefaultAnchorRelative);
  if (!anchor_data_) {
    return std::nullopt;
  }
  const std::optional<LayoutUnit> length = anchor_data_->evaluator->Evaluate(
      query, element_ ? element_->TreeIdOf(value_tree_) : StyleTreeId(),
      percentage, anchor_data_->default_anchor, anchor_data_->area);
  return length ? std::optional(length->ToDouble()) : std::nullopt;
}

// A unit of the root's glyphs also counts as one of the element's, as a web
// font of the root can load without another style of the root.
double CssToLengthConversionData::FontRelativeSize(CssUnit unit) const {
  const FontSizeStyle& font = font_sizes_.style;
  const FontSizeStyle& root_font = font_sizes_.root_style;
  switch (unit) {
    case CssUnit::kEms:
    case CssUnit::kQuirkyEms:
      SetFlag(kEm);
      return Em(font, zoom());
    case CssUnit::kRems:
      SetFlag(kRootFontRelative);
      return Em(root_font, zoom());
    case CssUnit::kExs:
      SetFlag(kGlyphRelative);
      return Ex(font, zoom());
    case CssUnit::kRexs:
      SetFlag(kRexRelative);
      SetFlag(kGlyphRelative);
      SetFlag(kRootFontRelative);
      return Ex(root_font, zoom());
    case CssUnit::kChs:
      SetFlag(kChRelative);
      SetFlag(kGlyphRelative);
      return Ch(font, zoom());
    case CssUnit::kRchs:
      SetFlag(kRchRelative);
      SetFlag(kGlyphRelative);
      SetFlag(kRootFontRelative);
      return Ch(root_font, zoom());
    case CssUnit::kIcs:
      SetFlag(kIcRelative);
      SetFlag(kGlyphRelative);
      return Ic(font, zoom());
    case CssUnit::kRics:
      SetFlag(kRicRelative);
      SetFlag(kGlyphRelative);
      SetFlag(kRootFontRelative);
      return Ic(root_font, zoom());
    case CssUnit::kCaps:
      SetFlag(kCapRelative);
      SetFlag(kGlyphRelative);
      return Cap(font, zoom());
    case CssUnit::kRcaps:
      SetFlag(kRcapRelative);
      SetFlag(kGlyphRelative);
      SetFlag(kRootFontRelative);
      return Cap(root_font, zoom());
    case CssUnit::kLhs:
      SetFlag(kLhRelative);
      SetFlag(kGlyphRelative);
      return Lh(line_heights_.style, zoom());
    case CssUnit::kRlhs:
      SetFlag(kRlhRelative);
      SetFlag(kGlyphRelative);
      SetFlag(kRootFontRelative);
      return Lh(line_heights_.root_style, zoom());
    default:
      NOTREACHED();
  }
}

double CssToLengthConversionData::ViewportWidth(Viewport viewport) const {
  switch (viewport) {
    case Viewport::kDefault:
      SetFlag(kViewport);
      return viewport_size_.large_width;
    case Viewport::kSmall:
      SetFlag(kSmallLargeViewport);
      return viewport_size_.small_width;
    case Viewport::kLarge:
      SetFlag(kSmallLargeViewport);
      return viewport_size_.large_width;
    case Viewport::kDynamic:
      SetFlag(kDynamicViewport);
      return viewport_size_.dynamic_width;
  }
}

double CssToLengthConversionData::ViewportHeight(Viewport viewport) const {
  switch (viewport) {
    case Viewport::kDefault:
      SetFlag(kViewport);
      return viewport_size_.large_height;
    case Viewport::kSmall:
      SetFlag(kSmallLargeViewport);
      return viewport_size_.small_height;
    case Viewport::kLarge:
      SetFlag(kSmallLargeViewport);
      return viewport_size_.large_height;
    case Viewport::kDynamic:
      SetFlag(kDynamicViewport);
      return viewport_size_.dynamic_height;
  }
}

// Blink asks for the small viewport whether or not there is a container.
double CssToLengthConversionData::ContainerWidth() const {
  SetFlag(kContainerRelative);
  const double fallback = ViewportWidth(Viewport::kSmall);
  return element_ ? element_->ContainerWidth().value_or(fallback) : fallback;
}

double CssToLengthConversionData::ContainerHeight() const {
  SetFlag(kContainerRelative);
  const double fallback = ViewportHeight(Viewport::kSmall);
  return element_ ? element_->ContainerHeight().value_or(fallback) : fallback;
}

bool CssToLengthConversionData::IsHorizontalWritingMode() const {
  SetFlag(kLogicalDirectionRelative);
  return mitto::IsHorizontalWritingMode(writing_mode_);
}

}  // namespace mitto
