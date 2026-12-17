// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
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

#include "mitto/style/font_size_style.h"

#include <utility>

#include "base/check.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/length_functions.h"

namespace mitto {

FontSizeStyle::FontSizeStyle() = default;
FontSizeStyle::FontSizeStyle(scoped_refptr<const StyleFont> font,
                             Length line_height,
                             float effective_zoom)
    : font(std::move(font)),
      line_height(std::move(line_height)),
      effective_zoom(effective_zoom) {}
FontSizeStyle::FontSizeStyle(const FontSizeStyle&) = default;
FontSizeStyle& FontSizeStyle::operator=(const FontSizeStyle&) = default;
FontSizeStyle::~FontSizeStyle() = default;

float FontSizeStyle::ComputedLineHeight() const {
  // The font's own spacing, for normal.
  if (line_height.IsAuto()) {
    return font->GetFont().PrimaryFont().metrics().line_spacing;
  }
  if (line_height.HasPercent()) {
    return TruncateToLayoutUnit(FloatValueForLength(
        line_height,
        TruncateToLayoutUnit(font->GetFontDescription().computed_size)));
  }
  DCHECK(line_height.IsFixed());
  return line_height.Pixels();
}

}  // namespace mitto
