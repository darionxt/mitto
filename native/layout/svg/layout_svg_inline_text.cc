// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
// Copyright (C) 2006 Apple Computer Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2008 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline_text.cc

#include "mitto/layout/svg/layout_svg_inline_text.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_size_functions.h"
#include "mitto/style/length.h"

namespace mitto {

namespace {

// Turn tabs, newlines and carriage returns into spaces. In the future this
// should be removed in favor of letting the generic white-space code handle
// this.
std::u16string NormalizeWhitespace(std::u16string text) {
  std::ranges::replace_if(
      text, [](char16_t c) { return c == u'\t' || c == u'\n' || c == u'\r'; },
      u' ');
  return text;
}

}  // namespace

LayoutSVGInlineText::LayoutSVGInlineText(Node* node, std::u16string text)
    : LayoutText(node, NormalizeWhitespace(std::move(text))) {
  SetSvgType(SvgType::kInlineText);
}

LayoutSVGInlineText::~LayoutSVGInlineText() = default;

const char* LayoutSVGInlineText::GetName() const {
  return "LayoutSVGInlineText";
}

void LayoutSVGInlineText::TextDidChange() {
  SetTextInternal(NormalizeWhitespace(OriginalText()));
  LayoutText::TextDidChange();
  LayoutSVGText::NotifySubtreeStructureChanged(this);
}

void LayoutSVGInlineText::StyleDidChange(const ComputedStyle* old_style,
                                         const ComputedStyle& new_style) {
  LayoutText::StyleDidChange(old_style, new_style);
  UpdateScaledFont();

  const bool new_collapse = new_style.ShouldCollapseWhiteSpaces();
  const bool old_collapse = old_style && old_style->ShouldCollapseWhiteSpaces();
  if (old_collapse != new_collapse) {
    TextDidChange();
    return;
  }

  if (!SelfNeedsFullLayout()) {
    return;
  }

  // The text metrics may be influenced by style changes.
  if (LayoutSVGText* const text =
          LayoutSVGText::LocateLayoutSVGTextAncestor(this)) {
    text->SetNeedsTextMetricsUpdate();
    text->SetNeedsLayout();
  }
}

bool LayoutSVGInlineText::IsFontFallbackValid() const {
  return LayoutText::IsFontFallbackValid() &&
         ScaledFont().GetFont().HasValidFallbackList();
}

void LayoutSVGInlineText::InvalidateLayoutForFontUpdates() {
  if (HasStyle() && !IsFontFallbackValid()) {
    LayoutSVGText::NotifySubtreeStructureChanged(this);
  }
  LayoutText::InvalidateLayoutForFontUpdates();
}

gfx::RectF LayoutSVGInlineText::ObjectBoundingBox() const {
  DCHECK(IsInInlineFormattingContext());

  gfx::RectF bounds;
  InlineCursor cursor;
  cursor.MoveTo(*this);
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    const FragmentItem& item = *cursor.CurrentItem();
    if (item.IsSvgText()) {
      bounds.Union(item.ObjectBoundingBox());
    }
  }
  return bounds;
}

void LayoutSVGInlineText::UpdateScaledFont() {
  scaled_font_ = ComputeNewScaledFontForStyle(*this, scaling_factor_);
}

// static
float LayoutSVGInlineText::ComputeFontScale(const LayoutObject& object) {
  if (object.Style().GetFontDescription().text_rendering ==
      StyleFontDescription::TextRendering::kGeometricPrecision) {
    return 1;
  }
  const float scaling_factor =
      svg_layout_support::CalculateScreenFontSizeScalingFactor(object);
  return !scaling_factor ? 1 : scaling_factor;
}

// static
scoped_refptr<const StyleFont>
LayoutSVGInlineText::ComputeNewScaledFontForStyle(const LayoutObject& object,
                                                  float& scaling_factor) {
  const ComputedStyle& style = object.Style();

  // Alter font-size to the right on-screen value to avoid scaling the glyphs
  // themselves, except when GeometricPrecision is specified.
  scaling_factor = ComputeFontScale(object);

  const StyleFontDescription& unscaled = style.GetFontDescription();
  // As an absolute size, it has no minimum.
  const float scaled_font_size = ComputedFontSize(
      unscaled.specified_size, scaling_factor, /*is_absolute_size=*/true);
  if (scaled_font_size == unscaled.computed_size) {
    return style.GetFont();
  }

  StyleFontDescription description = unscaled;
  description.computed_size = scaled_font_size;
  if (description.size_adjust) {
    if (const std::optional<float> adjusted_size =
            fonts::MetricsMultiplierAdjustedFontSize(
                style.GetFont()->GetFont().PrimaryFont(),
                description.ToFontDescription())) {
      description.adjusted_size = *adjusted_size;
    }
  }

  const float zoom = style.EffectiveZoom();
  description.letter_spacing =
      Length::Fixed(description.LetterSpacing() * scaling_factor / zoom);
  description.word_spacing =
      Length::Fixed(description.WordSpacing() * scaling_factor / zoom);

  return style.GetFont()->WithDescription(std::move(description));
}

}  // namespace mitto
