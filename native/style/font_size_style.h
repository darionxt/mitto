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
//
// The part of a style that the units of a font and of a line go by.
//
// Upstream: third_party/blink/renderer/core/style/font_size_style.h
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#ifndef MITTO_STYLE_FONT_SIZE_STYLE_H_
#define MITTO_STYLE_FONT_SIZE_STYLE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"

namespace mitto {

struct FontSizeStyle {
  // Of no font, which lh and rlh are 0 of.
  FontSizeStyle();
  FontSizeStyle(scoped_refptr<const StyleFont> font,
                Length line_height,
                float effective_zoom);
  FontSizeStyle(const FontSizeStyle&);
  FontSizeStyle& operator=(const FontSizeStyle&);
  ~FontSizeStyle();

  // In CSS pixels.
  float SpecifiedFontSize() const {
    return font->GetFontDescription().specified_size;
  }
  // What line-height is in pixels, with the zoom that the font has, as Blink's
  // ComputedLineHeight().
  float ComputedLineHeight() const;

  scoped_refptr<const StyleFont> font;
  Length line_height;
  // How much larger than its specified size the font is.
  float effective_zoom = 1;
};

}  // namespace mitto

#endif  // MITTO_STYLE_FONT_SIZE_STYLE_H_
