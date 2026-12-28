// This file is part of the theme implementation for form controls in WebCore.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Computer, Inc.
//
// Copyright (C) 2007 Apple Inc.
// Copyright (C) 2007 Alp Toker <alp@atoker.com>
// Copyright (C) 2008 Collabora Ltd.
// Copyright (C) 2008, 2009 Google Inc.
// Copyright (C) 2009 Kenneth Rohde Christiansen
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
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
//
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme_default.cc
// Upstream: third_party/blink/renderer/core/html/forms/base_button_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/multiple_fields_temporal_input_type_view.cc
// Upstream: ui/native_theme/native_theme_base.cc

#include "mitto/dom/layout_theme.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "base/containers/fixed_flat_map.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"

namespace mitto {

namespace {

// InputType::AutoAppearance().
AppearanceValue AutoAppearanceForInput(const std::u16string& type) {
  static constexpr auto kAppearances =
      base::MakeFixedFlatMap<std::u16string_view, AppearanceValue>({
          {u"button", AppearanceValue::kPushButton},
          {u"checkbox", AppearanceValue::kCheckbox},
          {u"color", AppearanceValue::kSquareButton},
          {u"file", AppearanceValue::kNone},
          {u"hidden", AppearanceValue::kNone},
          {u"image", AppearanceValue::kNone},
          {u"radio", AppearanceValue::kRadio},
          {u"range", AppearanceValue::kSliderHorizontal},
          {u"reset", AppearanceValue::kPushButton},
          {u"search", AppearanceValue::kSearchField},
          {u"submit", AppearanceValue::kPushButton},
      });
  const auto found = kAppearances.find(type);
  return found == kAppearances.end() ? AppearanceValue::kTextField
                                     : found->second;
}

// What `appearance: auto` stands for.
AppearanceValue AutoAppearanceFor(const Element& element) {
  if (!element.IsHTMLElement()) {
    return AppearanceValue::kNone;
  }
  const std::u16string_view name = element.LocalName();
  if (name == u"button") {
    return AppearanceValue::kButton;
  }
  if (name == u"meter") {
    return AppearanceValue::kMeter;
  }
  if (name == u"progress") {
    return AppearanceValue::kProgressBar;
  }
  if (name == u"textarea") {
    return AppearanceValue::kTextArea;
  }
  if (name == u"select") {
    return static_cast<const HTMLSelectElement&>(element).UsesMenuList()
               ? AppearanceValue::kMenulist
               : AppearanceValue::kListbox;
  }
  if (name == u"input") {
    return AutoAppearanceForInput(
        static_cast<const HTMLInputElement&>(element).Type());
  }
  if (element.IsInUserAgentShadowRoot()) {
    const std::u16string* const id = element.FindAttribute(u"id");
    if (id && *id == kIdSliderThumb) {
      return AppearanceValue::kSliderThumbHorizontal;
    }
    if (id && *id == kIdSpinButton) {
      return AppearanceValue::kInnerSpinButton;
    }
    if (id && *id == kIdSearchClearButton) {
      return AppearanceValue::kSearchFieldCancelButton;
    }
    // These two have no id.
    if (IsSliderContainer(element)) {
      return AppearanceValue::kSliderHorizontal;
    }
    if (element.ShadowPseudoId() == kPseudoMeterInnerElement) {
      return AppearanceValue::kMeter;
    }
  }
  return AppearanceValue::kNone;
}

// AdjustAppearanceWithElementType(): a look other than the element's own
// counts only for some elements.
AppearanceValue AppearanceFor(
    AppearanceValue appearance,
    AppearanceValue auto_appearance,
    const Element& element,
    const StyleResolverState::ElementContext& context) {
  if (appearance == auto_appearance) {
    return appearance;
  }
  bool is_allowed = false;
  switch (appearance) {
    case AppearanceValue::kNone:
    case AppearanceValue::kMediaSlider:
    case AppearanceValue::kMediaSliderThumb:
    case AppearanceValue::kMediaVolumeSlider:
    case AppearanceValue::kMediaVolumeSliderThumb:
    case AppearanceValue::kMediaControl:
      is_allowed = true;
      break;
    case AppearanceValue::kBaseSelect:
    case AppearanceValue::kBase:
      is_allowed = context.SupportsBaseAppearance(appearance);
      break;
    // Other names for auto.
    // https://drafts.csswg.org/css-ui-4/#typedef-appearance-compat-auto
    case AppearanceValue::kAuto:
    case AppearanceValue::kCheckbox:
    case AppearanceValue::kRadio:
    case AppearanceValue::kPushButton:
    case AppearanceValue::kSquareButton:
    case AppearanceValue::kInnerSpinButton:
    case AppearanceValue::kListbox:
    case AppearanceValue::kMenulist:
    case AppearanceValue::kMeter:
    case AppearanceValue::kProgressBar:
    case AppearanceValue::kSliderHorizontal:
    case AppearanceValue::kSliderThumbHorizontal:
    case AppearanceValue::kSearchField:
    case AppearanceValue::kSearchFieldCancelButton:
    case AppearanceValue::kTextArea:
      break;
    case AppearanceValue::kButton:
      is_allowed = auto_appearance == AppearanceValue::kPushButton ||
                   auto_appearance == AppearanceValue::kSquareButton;
      break;
    case AppearanceValue::kMenulistButton:
      is_allowed = auto_appearance == AppearanceValue::kMenulist;
      break;
    case AppearanceValue::kSliderVertical:
      is_allowed = auto_appearance == AppearanceValue::kSliderHorizontal;
      break;
    case AppearanceValue::kSliderThumbVertical:
      is_allowed = auto_appearance == AppearanceValue::kSliderThumbHorizontal;
      break;
    case AppearanceValue::kTextField:
      is_allowed = auto_appearance == AppearanceValue::kSearchField;
      break;
  }
  return is_allowed ? appearance : auto_appearance;
}

// IsControlStyled(): whether the author's own look takes the place of it.
bool IsStyledByAuthor(AppearanceValue appearance,
                      const ComputedStyleBuilder& builder) {
  const bool has_background_or_border =
      builder.HasAuthorBackground() || builder.HasAuthorBorder();
  switch (appearance) {
    case AppearanceValue::kPushButton:
    case AppearanceValue::kSquareButton:
    case AppearanceValue::kButton:
    case AppearanceValue::kProgressBar:
    case AppearanceValue::kMeter:
      return has_background_or_border;
    case AppearanceValue::kMenulist:
    case AppearanceValue::kSearchField:
    case AppearanceValue::kTextArea:
    case AppearanceValue::kTextField:
      return has_background_or_border || builder.BoxShadow();
    default:
      return false;
  }
}

// A control is a block, or an inline block.
EDisplay DisplayOfControl(EDisplay display) {
  switch (display) {
    case EDisplay::kInline:
    case EDisplay::kInlineTable:
    case EDisplay::kTableRowGroup:
    case EDisplay::kTableHeaderGroup:
    case EDisplay::kTableFooterGroup:
    case EDisplay::kTableRow:
    case EDisplay::kTableColumnGroup:
    case EDisplay::kTableColumn:
    case EDisplay::kTableCell:
    case EDisplay::kTableCaption:
      return EDisplay::kInlineBlock;
    case EDisplay::kListItem:
    case EDisplay::kTable:
      return EDisplay::kBlock;
    default:
      return display;
  }
}

// AdjustCheckboxStyle() and AdjustRadioStyle(): the theme draws the whole of
// the box, with a border and padding of its own.
void AdjustCheckable(AppearanceValue appearance,
                     const bindings::RuntimeFeatureSet& features,
                     ComputedStyleBuilder& builder) {
  builder.ResetPaddingTop();
  builder.ResetPaddingRight();
  builder.ResetPaddingBottom();
  builder.ResetPaddingLeft();

  builder.ResetBorderImage();
  builder.ResetBorderTopStyle();
  builder.ResetBorderTopWidth();
  builder.ResetBorderTopColor();
  builder.ResetBorderRightStyle();
  builder.ResetBorderRightWidth();
  builder.ResetBorderRightColor();
  builder.ResetBorderBottomStyle();
  builder.ResetBorderBottomWidth();
  builder.ResetBorderBottomColor();
  builder.ResetBorderLeftStyle();
  builder.ResetBorderLeftWidth();
  builder.ResetBorderLeftColor();

  // The shape that the theme draws, which shadows and outlines go around.
  const bool is_round =
      appearance == AppearanceValue::kRadio &&
      features.IsEnabled(
          bindings::RuntimeFeature::kRadioButtonCircularBorderRadius);
  const Length radius = is_round ? Length::Percent(50) : Length::Fixed(0);
  const LengthSize radii(radius, radius);
  builder.SetBorderTopLeftRadius(radii);
  builder.SetBorderTopRightRadius(radii);
  builder.SetBorderBottomLeftRadius(radii);
  builder.SetBorderBottomRightRadius(radii);

  builder.SetShouldIgnoreOverflowPropertyForInlineBlockBaseline();
  builder.SetInlineBlockBaselineEdge(EInlineBlockBaselineEdge::kBorderBox);
}

// AdjustInnerSpinButtonStyle(): as wide as the theme's scrollbar, which has
// kScrollbarThickness of the Fluent theme.
void AdjustInnerSpinButton(ComputedStyleBuilder& builder) {
  constexpr float kWidth = 15;
  const Length size = Length::Fixed(kWidth * builder.EffectiveZoom());
  if (IsHorizontalWritingMode(builder.GetWritingMode())) {
    builder.SetWidth(size);
    builder.SetMinWidth(size);
  } else {
    builder.SetHeight(size);
    builder.SetMinHeight(size);
  }
}

// LayoutThemeDefault's AdjustSearchFieldCancelButtonStyle(): its size goes by
// the font's.
void AdjustSearchFieldCancelButton(ComputedStyleBuilder& builder) {
  // These values all match Safari/Win.
  constexpr float kDefaultControlFontPixelSize = 13;
  constexpr float kDefaultCancelButtonSize = 9;
  constexpr float kMinCancelButtonSize = 5;
  constexpr float kMaxCancelButtonSize = 21;

  const float font_scale = builder.FontSize() / kDefaultControlFontPixelSize;
  const Length size = Length::Fixed(static_cast<int>(
      std::lround(std::clamp(kDefaultCancelButtonSize * font_scale,
                             kMinCancelButtonSize, kMaxCancelButtonSize))));
  builder.SetWidth(size);
  builder.SetHeight(size);
}

}  // namespace

void AdjustSliderThumbSize(ComputedStyleBuilder& builder) {
  // Both sides of the theme's kSliderThumb.
  constexpr float kThickness = 16;
  const AppearanceValue appearance = builder.EffectiveAppearance();
  if (appearance == AppearanceValue::kSliderThumbHorizontal ||
      appearance == AppearanceValue::kSliderThumbVertical) {
    const Length size = Length::Fixed(kThickness * builder.EffectiveZoom());
    builder.SetWidth(size);
    builder.SetHeight(size);
  }
}

void AdjustForTheme(const Element& element,
                    const StyleResolverState::ElementContext& context,
                    const bindings::RuntimeFeatureSet& features,
                    ComputedStyleBuilder& builder) {
  const AppearanceValue auto_appearance = AutoAppearanceFor(element);
  AppearanceValue appearance =
      AppearanceFor(builder.Appearance(), auto_appearance, element, context);
  if (IsStyledByAuthor(appearance, builder)) {
    appearance = appearance == AppearanceValue::kMenulist
                     ? AppearanceValue::kMenulistButton
                     : AppearanceValue::kNone;
  }
  builder.SetEffectiveAppearance(appearance);

  // IsLaidOutAsWidget().
  if (appearance != AppearanceValue::kNone ||
      auto_appearance != AppearanceValue::kNone) {
    builder.SetDisplay(DisplayOfControl(builder.Display()));
  }

  switch (appearance) {
    case AppearanceValue::kCheckbox:
    case AppearanceValue::kRadio:
      AdjustCheckable(appearance, features, builder);
      break;
    case AppearanceValue::kInnerSpinButton:
      AdjustInnerSpinButton(builder);
      break;
    case AppearanceValue::kSearchFieldCancelButton:
      AdjustSearchFieldCancelButton(builder);
      break;
    case AppearanceValue::kSliderThumbHorizontal:
    case AppearanceValue::kSliderThumbVertical:
      AdjustSliderThumbSize(builder);
      break;
    case AppearanceValue::kMenulist:
    case AppearanceValue::kMenulistButton:
    case AppearanceValue::kPushButton:
      builder.ResetLineHeight();
      break;
    default:
      if (IsSliderContainer(element)) {
        builder.SetEffectiveAppearance(AppearanceValue::kNone);
      }
      break;
  }
}

}  // namespace mitto
