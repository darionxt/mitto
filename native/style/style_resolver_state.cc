// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_state.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc

#include "mitto/style/style_resolver_state.h"

#include <utility>

#include "base/check_op.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/property_registry.h"
#include "mitto/style/anchor_evaluator.h"
#include "mitto/style/font_size_style.h"

namespace mitto {

StyleResolverState::StyleResolverState(const Options& options)
    : options_(options),
      viewport_size_(options.viewport_size),
      // A highlight takes every property from its parent's, inherited or not:
      // https://drafts.csswg.org/css-pseudo-4/#highlight-cascade
      builder_(is_for_highlight() ? ComputedStyleBuilder(options.parent_style)
               : options.base_style
                   ? ComputedStyleBuilder(*options.base_style)
                   : ComputedStyleBuilder(options.initial_style,
                                          options.parent_style,
                                          options.shadow_boundary)),
      font_builder_(builder_,
                    options.font_cache,
                    options.quirks_mode,
                    options.font_selector) {
  DCHECK_EQ(is_for_highlight(), !!options.originating_style);
  if (is_for_highlight()) {
    builder_.CopyHighlightPropertiesFrom(*options.originating_style);
  }
  builder_.SetStyleType(options.pseudo_id);
  if (options.base_style) {
    UpdateLineHeight();
  }
}

StyleResolverState::~StyleResolverState() = default;

const PropertyRegistration* StyleResolverState::Registration(
    std::u16string_view name) const {
  return options_.property_registry
             ? options_.property_registry->Registration(name)
             : nullptr;
}

const CssToLengthConversionData& StyleResolverState::LengthConversionData() {
  if (!conversion_data_) {
    conversion_data_.emplace(builder_, &parent_style(), root_style(),
                             viewport_size_, builder_.EffectiveZoom(),
                             length_conversion_flags_, &element());
    conversion_data_->SetValueTree(value_tree_);
    if (has_line_height_) {
      // By the document element's own style, whatever root_style() is.
      conversion_data_->SetLineHeights(
          {builder_.GetFontSizeStyle(), options_.root_style});
    }
    if (anchor_evaluator()) {
      conversion_data_->SetAnchorData({*anchor_evaluator(),
                                       builder_.GetDefaultAnchorData(),
                                       builder_.PositionAreaOffsets()});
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
  CssToLengthConversionData data(
      builder_.GetWritingMode(), {font, root_style()},
      {parent_style().GetFontSizeStyle(), root_style()}, viewport_size_,
      /*zoom=*/1, length_conversion_flags_, &element());
  data.SetValueTree(value_tree_);
  return data;
}

void StyleResolverState::SetValueTree(const Node* tree) {
  value_tree_ = tree;
  if (conversion_data_) {
    conversion_data_->SetValueTree(tree);
  }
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
    font_builder_.DidChangeWritingMode();
  }
}

void StyleResolverState::SetTextOrientation(ETextOrientation text_orientation) {
  if (builder_.GetTextOrientation() != text_orientation) {
    builder_.SetTextOrientation(text_orientation);
    font_builder_.DidChangeTextOrientation();
  }
}

void StyleResolverState::SetPositionAnchor(StyleKeywordOrName position_anchor) {
  if (builder_.PositionAnchor() != position_anchor) {
    builder_.SetPositionAnchor(std::move(position_anchor));
    InvalidateLengthConversionData();
  }
}

void StyleResolverState::SetPositionArea(PositionArea position_area) {
  if (builder_.GetPositionArea() == position_area) {
    return;
  }
  builder_.SetPositionArea(position_area);
  InvalidateLengthConversionData();
  if (position_area.IsNone()) {
    return;
  }
  builder_.SetHasAnchorFunctions();
  if (anchor_evaluator()) {
    builder_.SetPositionAreaOffsets(
        anchor_evaluator()->ComputePositionAreaOffsets(
            builder_.GetDefaultAnchorData()));
  }
}

void StyleResolverState::ApplyAnchorData() {
  if (length_conversion_flags_ & CssToLengthConversionData::kAnchorRelative) {
    builder_.SetHasAnchorFunctions();
  }
  if (length_conversion_flags_ &
      CssToLengthConversionData::kDefaultAnchorRelative) {
    builder_.SetHasDefaultAnchorFunctions();
  }
  if (anchor_evaluator()) {
    builder_.SetAnchorCenterOffset(
        anchor_evaluator()->ComputeAnchorCenterOffset(
            builder_.GetDefaultAnchorData(), builder_.PositionAreaOffsets()));
    builder_.SetHasAnchorEvaluator();
  }
}

void StyleResolverState::BeginSecondCascade() {
  viewport_size_ = options_.viewport_size;
  has_line_height_ = false;
  InvalidateLengthConversionData();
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
  const int thickness = builder_.ScrollbarWidth() == EScrollbarWidth::kThin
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
  while (const auto* const pair = DynamicTo<CssLightDarkValuePair>(resolved)) {
    resolved = builder_.DarkColorScheme() ? &pair->Dark() : &pair->Light();
  }
  return *resolved;
}

}  // namespace mitto
