// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2008 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/forms/layout_text_control.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_text_area_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/box_fragment_painter.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_offset.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"

namespace mitto {

namespace {

// kFontFamiliesWithInvalidCharWidth.
constexpr auto kFamiliesWithInvalidCharWidth =
    base::MakeFixedFlatSet<std::u16string_view>({
        u"American Typewriter",
        u"Arial Hebrew",
        u"Chalkboard",
        u"Cochin",
        u"Corsiva Hebrew",
        u"Courier",
        u"Euphemia UCAS",
        u"Geneva",
        u"Gill Sans",
        u"Hei",
        u"Helvetica",
        u"Hoefler Text",
        u"InaiMathi",
        u"Kai",
        u"Lucida Grande",
        u"Marker Felt",
        u"Monaco",
        u"Mshtakan",
        u"New Peninim MT",
        u"Osaka",
        u"Raanana",
        u"STHeiti",
        u"Symbol",
        u"Times",
        u"Apple Braille",
        u"Apple LiGothic",
        u"Apple LiSung",
        u"Apple Symbols",
        u"AppleGothic",
        u"AppleMyungjo",
        u"#GungSeo",
        u"#HeadLineA",
        u"#PCMyungjo",
        u"#PilGi",
    });

// ComputeTextWidth() of "0".
float ZeroTextWidth(const fonts::Font& font) {
  constexpr std::u16string_view kZero = u"0";
  if (font.description().orientation !=
      fonts::FontOrientation::kVerticalMixed) {
    return font.Shape(kZero).Width();
  }
  // Blink cuts the text by the orientation of its characters, as it is in
  // 16-bit storage. The shaper here does not cut a text all of Latin-1.
  const std::vector<fonts::RunSegmenter::Range> segments =
      fonts::RunSegmenter::Segment(kZero,
                                   fonts::FontOrientation::kVerticalMixed);
  return fonts::HarfBuzzShaper(font.cache(), kZero, segments)
      .Shape(font, TextDirection::kLtr, 0, static_cast<uint32_t>(kZero.size()))
      .Width();
}

// The room that a number field's spin button takes beside its text.
LayoutUnit AddSpinButton(const HTMLInputElement& input,
                         LayoutUnit inline_size) {
  const ShadowRoot* const root = input.UserAgentShadowRoot();
  const Element* const spin_button =
      root ? root->GetElementById(kIdSpinButton) : nullptr;
  const auto* const spin_box =
      spin_button ? DynamicTo<LayoutBox>(spin_button->GetLayoutObject())
                  : nullptr;
  if (!spin_box) {
    return inline_size;
  }
  const PhysicalBoxStrut border_padding =
      spin_box->BorderOutsets() + spin_box->PaddingOutsets();
  inline_size += spin_box->IsHorizontalWritingMode()
                     ? border_padding.HorizontalSum()
                     : border_padding.VerticalSum();
  // The width of the box is not known yet, so its style's counts.
  const Length& logical_width = spin_box->Style().LogicalWidth();
  if (logical_width.IsPercent()) {
    const float value = logical_width.Percent();
    if (value != 100.f) {
      inline_size += inline_size * value / (100.f - value);
    }
  } else if (logical_width.IsFixed()) {
    inline_size += LayoutUnit(logical_width.Pixels());
  }
  return inline_size;
}

const LayoutBox* InnerEditorBox(const TextControlElement& control) {
  const Element* const inner_editor = control.InnerEditorElement();
  return inner_editor ? DynamicTo<LayoutBox>(inner_editor->GetLayoutObject())
                      : nullptr;
}

}  // namespace

// For font families where any of the fonts don't have a valid entry in the OS/2
// table for avgCharWidth, fallback to the legacy webkit behavior of getting the
// avgCharWidth from the width of a '0'. This only seems to apply to a fixed
// number of Mac fonts, but, in order to get similar rendering across platforms,
// we do this check for all platforms.
bool HasValidAvgCharWidth(const fonts::Font& font) {
  const fonts::SimpleFontData& font_data = font.PrimaryFont();
  // Some fonts match avgCharWidth to CJK full-width characters.
  // Heuristic check to avoid such fonts.
  if (font_data.avg_char_width() > font_data.ZeroInlineSize() * 1.7) {
    return false;
  }

  // Without a family, the text has the page's default font, whose name Blink
  // has for it.
  const std::vector<fonts::FontFamily>& families = font.description().families;
  return families.empty() ||
         !kFamiliesWithInvalidCharWidth.contains(families.front().name);
}

float GetAvgCharWidth(const ComputedStyle& style) {
  const fonts::Font& font = style.GetFont()->GetFont();
  if (!HasValidAvgCharWidth(font)) {
    return ZeroTextWidth(font);
  }
  const float width = font.PrimaryFont().avg_char_width();
  // We apply round() only if the fractional part of `width` is >= 0.5
  // because:
  // * We have done it for a long time.
  // * Removing round() would make the intrinsic width smaller, and it
  //   would have a compatibility risk.
  return std::max(width, std::round(width));
}

LayoutUnit TextFieldIntrinsicInlineSize(const HTMLInputElement& input,
                                        const LayoutBox& box) {
  const auto [size, includes_decoration] =
      input.GetInputType().GetSizeWithDecoration();
  const int factor = size > 0 ? size : 20;

  const float char_width = GetAvgCharWidth(box.Style());
  float float_result = char_width * factor;

  // For text inputs, IE adds some extra width.
  const fonts::Font& font = box.Style().GetFont()->GetFont();
  const float max_char_width =
      HasValidAvgCharWidth(font) ? font.PrimaryFont().max_char_width() : 0.f;
  if (max_char_width > char_width) {
    float_result += max_char_width - char_width;
  }

  const LayoutUnit result(std::ceil(float_result));
  return includes_decoration ? AddSpinButton(input, result) : result;
}

LayoutUnit TextFieldIntrinsicBlockSize(const HTMLInputElement& input,
                                       const LayoutBox& box) {
  // The inner editor may have no box, as a page can set `display: none` for
  // ::-webkit-textfield-decoration-container.
  const LayoutBox* const editor_box = InnerEditorBox(input);
  return (editor_box ? *editor_box : box)
      .FirstLineStyleRef()
      .ComputedLineHeightAsFixed();
}

LayoutUnit TextAreaIntrinsicInlineSize(const HTMLTextAreaElement& textarea,
                                       const LayoutBox& box) {
  // Always add the scrollbar thickness for 'overflow:auto'.
  const ComputedStyle& style = box.Style();
  const EOverflow overflow = style.OverflowBlockDirection();
  const int scrollbar_thickness =
      overflow == EOverflow::kScroll || overflow == EOverflow::kAuto
          ? Scrollbars::Thickness(box)
          : 0;
  return LayoutUnit(std::ceil(GetAvgCharWidth(style) * textarea.Cols())) +
         scrollbar_thickness;
}

LayoutUnit TextAreaIntrinsicBlockSize(const HTMLTextAreaElement& textarea,
                                      const LayoutBox& box) {
  // Only add the scrollbar thickness for 'overflow: scroll'.
  const int scrollbar_thickness =
      box.Style().OverflowInlineDirection() == EOverflow::kScroll
          ? Scrollbars::Thickness(box)
          : 0;

  // The first line's box, which ::first-line of the page does not style.
  const LayoutBox* const editor_box = InnerEditorBox(textarea);
  const LayoutBox* const line_box =
      editor_box ? DynamicTo<LayoutBox>(editor_box->SlowFirstChild()) : nullptr;
  const LayoutBox& target_box =
      line_box ? *line_box : (editor_box ? *editor_box : box);
  return target_box.FirstLineStyleRef().ComputedLineHeightAsFixed() *
             textarea.Rows() +
         scrollbar_thickness;
}

void HandHitToInnerEditor(const LayoutBox& control_box,
                          const HitTestLocation& hit_test_location,
                          const PhysicalOffset& accumulated_offset,
                          HitTestResult& result) {
  Node* const node = result.InnerNode();
  const LayoutObject* const stop_node =
      result.GetHitTestRequest().GetStopNode();
  if (!node || (stop_node && NodeForHitTest(*stop_node) == node)) {
    return;
  }
  Element* const control = control_box.GetElement();
  TextControlInnerEditorElement* const inner_editor =
      AsTextControl(*control)->InnerEditorElement();
  const LayoutObject* const editor_object =
      inner_editor ? inner_editor->GetLayoutObject() : nullptr;
  if (!editor_object) {
    return;
  }

  // A hit of a text field's own box, as one over its border or padding, of any
  // region outside of its buttons, and of what is in the inner editor. Of a
  // <textarea>, the nodes of the text stay the ones hit.
  const bool is_editor_hit =
      node == control || node == inner_editor ||
      (control_box.IsTextField() &&
       (IsTextControlContainer(node) ||
        inner_editor->IsInclusiveAncestorOf(*node)));
  if (is_editor_hit) {
    // HitInnerEditorElement().
    result.SetNodeAndPosition(
        inner_editor, hit_test_location.Point() - accumulated_offset -
                          LocalToAncestorPoint(*editor_object, PhysicalOffset(),
                                               &control_box));
  }
}

}  // namespace mitto
