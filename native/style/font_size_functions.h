// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// Font sizes by keyword, and what font-size-adjust makes of a size.
//
// Upstream: third_party/blink/renderer/core/css/font_size_functions.h
// Upstream: third_party/blink/renderer/core/css/font_size_functions.cc

#ifndef MITTO_STYLE_FONT_SIZE_FUNCTIONS_H_
#define MITTO_STYLE_FONT_SIZE_FUNCTIONS_H_

#include <stdint.h>

#include <optional>

#include "mitto/css/css_value_id.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/style_font.h"

namespace mitto {

// What Chrome's settings have for `medium`, and for it in `monospace`.
inline constexpr int kDefaultFontSize = 16;
inline constexpr int kDefaultFixedFontSize = 13;
// font-size: medium, which is the initial value.
inline constexpr uint8_t kInitialFontSizeKeyword = 4;

// The number of a size's keyword, from 1 for xx-small to 8 for xxx-large, or
// nullopt for one that is none.
std::optional<uint8_t> FontSizeKeyword(CssValueId id);
// The size of a keyword in CSS pixels.
float FontSizeForKeyword(uint8_t keyword, bool is_monospace, bool quirks_mode);

// The size that a font has at `specified_size`, which a user can read unless
// the size is absolute.
float ComputedFontSize(float specified_size, float zoom, bool is_absolute_size);

// How large `metric` is for each pixel of the font's size, or nullopt if the
// font has none of it.
std::optional<float> FontAspectValue(
    const fonts::SimpleFontData& font,
    StyleFontDescription::SizeAdjust::Metric metric);

}  // namespace mitto

#endif  // MITTO_STYLE_FONT_SIZE_FUNCTIONS_H_
