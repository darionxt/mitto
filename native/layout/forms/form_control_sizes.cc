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
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/forms/form_control_sizes.h"

#include <algorithm>
#include <cmath>

#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/text_utils.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LayoutUnit FileUploadControlIntrinsicInlineSize(const HTMLInputElement& input,
                                                const LayoutBox& box) {
  // The margin-inline-end that the user agent's sheet gives
  // ::-webkit-file-upload-button.
  constexpr int kAfterButtonSpacing = 4;
  // The room for a file's name, in characters as wide as "0".
  constexpr int kDefaultWidthNumChars = 34;
  const float min_default_label_width =
      kDefaultWidthNumChars * ComputeTextWidth(u"0", box.Style());

  const std::u16string label =
      Locale::DefaultLocale().QueryString(Locale::StringId::kFileNoFileLabel);
  float default_label_width = ComputeTextWidth(label, box.Style());
  const HTMLInputElement* const button = input.GetInputType().UploadButton();
  if (auto* const button_box =
          button ? DynamicTo<LayoutBox>(button->GetLayoutObject()) : nullptr) {
    const ComputedStyle& button_style = button_box->Style();
    const WritingMode mode = button_style.GetWritingMode();
    ConstraintSpaceBuilder builder(mode, button_style.GetWritingDirection(),
                                   /*is_new_fc=*/true);
    const LayoutUnit max =
        BlockNode(button_box)
            .ComputeMinMaxSizes(mode, SizeType::kIntrinsic,
                                builder.ToConstraintSpace(),
                                MinMaxSizesInput::Unconstrained())
            .sizes.max_size;
    default_label_width +=
        max + (kAfterButtonSpacing * box.Style().EffectiveZoom());
  }
  return LayoutUnit(
      std::ceil(std::max(min_default_label_width, default_label_width)));
}

LayoutUnit SliderIntrinsicInlineSize(const LayoutBox& box) {
  constexpr int kDefaultTrackLength = 129;
  return LayoutUnit(kDefaultTrackLength * box.Style().EffectiveZoom());
}

LogicalSize CheckboxIntrinsicSize(const LayoutBox& box) {
  // WebThemeEngineDefault::GetSize() of either part on every system.
  constexpr int kSide = 13;
  const LayoutUnit side(kSide * box.Style().EffectiveZoom());
  return LogicalSize(side, side);
}

}  // namespace mitto
