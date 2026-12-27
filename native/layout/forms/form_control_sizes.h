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
//
// The sizes that controls other than text fields have of their own.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: ui/native_theme/native_theme_base.cc

#ifndef MITTO_LAYOUT_FORMS_FORM_CONTROL_SIZES_H_
#define MITTO_LAYOUT_FORMS_FORM_CONTROL_SIZES_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_size.h"

namespace mitto {

class HTMLInputElement;
class HTMLSelectElement;
class LayoutBox;

// The content of a file input: its button and the text beside it.
LayoutUnit FileUploadControlIntrinsicInlineSize(const HTMLInputElement& input,
                                                const LayoutBox& box);

// The content of a range input, and of the box around its track.
LayoutUnit SliderIntrinsicInlineSize(const LayoutBox& box);

// The content of a box that the theme draws as a checkbox or a radio button.
LogicalSize CheckboxIntrinsicSize(const LayoutBox& box);

// The content of a drop-down: its widest option and the arrow. Its height is
// that of a line, or kIndefiniteSize without the theme's look.
LayoutUnit MenuListIntrinsicInlineSize(const HTMLSelectElement& select,
                                       const LayoutBox& box);
LayoutUnit MenuListIntrinsicBlockSize(const LayoutBox& box);

// A row of a list box, whose items are laid out: the highest of them.
LayoutUnit ListBoxItemBlockSize(const HTMLSelectElement& select,
                                const LayoutBox& box);

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_FORM_CONTROL_SIZES_H_
