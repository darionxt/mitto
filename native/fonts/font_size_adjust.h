// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// `font-size-adjust`: its value, and what it makes of a font's size.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_size_adjust.h
// Upstream: third_party/blink/renderer/core/css/font_size_functions.h

#ifndef MITTO_FONTS_FONT_SIZE_ADJUST_H_
#define MITTO_FONTS_FONT_SIZE_ADJUST_H_

#include <stdint.h>

#include <compare>
#include <optional>

namespace mitto::fonts {

class SimpleFontData;
struct FontDescription;

// A number that a metric of the font is to be of its size. No number is
// `from-font`, before the style's first font gives one.
struct FontSizeAdjust {
  enum class Metric : uint8_t {
    kExHeight,
    kCapHeight,
    kChWidth,
    kIcWidth,
    kIcHeight,
  };

  auto operator<=>(const FontSizeAdjust& other) const = default;

  Metric metric = Metric::kExHeight;
  std::optional<float> value;
};

// How large `metric` is for each pixel of the font's size, or nullopt if the
// font has none of it.
std::optional<float> FontAspectValue(const SimpleFontData& font,
                                     FontSizeAdjust::Metric metric);

// The size at which `font` has the metric that the style asks for, or nullopt
// if the size stays.
std::optional<float> MetricsMultiplierAdjustedFontSize(
    const SimpleFontData& font,
    const FontDescription& description);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_SIZE_ADJUST_H_
