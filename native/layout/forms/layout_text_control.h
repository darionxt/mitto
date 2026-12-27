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
//
// The sizes that text fields and textareas have where their style leaves them
// open: so many characters of their font, and so many lines.
//
// Blink's boxes also renew the style of the inner editor when their own style
// changes, which the style engine does here.
//
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control.h
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control.cc
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_multi_line.cc
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_single_line.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc

#ifndef MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_H_
#define MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"

namespace mitto {

class ComputedStyle;
class HTMLInputElement;
class HTMLTextAreaElement;
class HitTestLocation;
class HitTestResult;
class LayoutBox;

namespace fonts {
class Font;
}  // namespace fonts

// Whether the average width that the font states can be counted on.
bool HasValidAvgCharWidth(const fonts::Font& font);

// What `size` and `cols` count, in pixels.
float GetAvgCharWidth(const ComputedStyle& style);

// The content sizes of the box of a control. The inline-size of a textarea has
// the room of a scrollbar that may come.
LayoutUnit TextFieldIntrinsicInlineSize(const HTMLInputElement& input,
                                        const LayoutBox& box);
LayoutUnit TextFieldIntrinsicBlockSize(const HTMLInputElement& input,
                                       const LayoutBox& box);
LayoutUnit TextAreaIntrinsicInlineSize(const HTMLTextAreaElement& textarea,
                                       const LayoutBox& box);
LayoutUnit TextAreaIntrinsicBlockSize(const HTMLTextAreaElement& textarea,
                                      const LayoutBox& box);

// The last part of NodeAtPoint() of the box of a text control, which is at
// `accumulated_offset`: a hit of the control that is none of its buttons is one
// of its inner editor.
void HandHitToInnerEditor(const LayoutBox& control_box,
                          const HitTestLocation& hit_test_location,
                          const PhysicalOffset& accumulated_offset,
                          HitTestResult& result);

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_H_
