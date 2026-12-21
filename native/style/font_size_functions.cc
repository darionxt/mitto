// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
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
// Copyright (C) 2005, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/font_size_functions.cc
// Upstream: third_party/blink/renderer/platform/fonts/simple_font_data.cc

#include "mitto/style/font_size_functions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "base/check_op.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

// The least size in pixels that Chrome's settings let a size go down to that
// is a multiple of another one.
constexpr float kMinimumLogicalFontSize = 6;

}  // namespace

std::optional<uint8_t> FontSizeKeyword(CssValueId id) {
  if (id == CssValueId::kWebkitXxxLarge) {
    id = CssValueId::kXxxLarge;
  }
  if (id < CssValueId::kXxSmall || id > CssValueId::kXxxLarge) {
    return std::nullopt;
  }
  return static_cast<uint8_t>(static_cast<int>(id) -
                              static_cast<int>(CssValueId::kXxSmall) + 1);
}

float FontSizeForKeyword(uint8_t keyword, bool is_monospace, bool quirks_mode) {
  // The rows of Blink's tables for the two sizes that Chrome's settings have.
  static constexpr std::array kSizes = {9, 10, 13, 16, 18, 24, 32, 48};
  static constexpr std::array kFixedSizes = {9, 10, 12, 13, 16, 20, 26, 39};
  static constexpr std::array kQuirksFixedSizes = {9,  9,  10, 13,
                                                   16, 20, 26, 40};
  CHECK_GE(keyword, 1);
  CHECK_LE(keyword, 8);
  const auto& sizes = !is_monospace ? kSizes
                      : quirks_mode ? kQuirksFixedSizes
                                    : kFixedSizes;
  return static_cast<float>(sizes[keyword - 1]);
}

float ComputedFontSize(float specified_size,
                       float zoom,
                       bool is_absolute_size) {
  // A text with a size of zero is hidden, and stays so.
  if (std::abs(specified_size) < std::numeric_limits<float>::epsilon()) {
    return 0;
  }
  if (!is_absolute_size) {
    specified_size = std::max(specified_size, kMinimumLogicalFontSize);
  }
  return std::min(kMaximumAllowedFontSize, specified_size * zoom);
}

std::optional<float> FontAspectValue(
    const fonts::SimpleFontData& font,
    StyleFontDescription::SizeAdjust::Metric metric) {
  using Metric = StyleFontDescription::SizeAdjust::Metric;
  const float font_size = font.platform_data().size();
  if (font_size == 0) {
    return std::nullopt;
  }
  const fonts::FontMetrics& metrics = font.metrics();
  // A metric that the font does not have counts as the font's size.
  std::optional<float> size;
  switch (metric) {
    case Metric::kExHeight:
      if (metrics.has_x_height) {
        size = metrics.x_height;
      }
      break;
    case Metric::kCapHeight:
      if (metrics.cap_height > 0) {
        size = metrics.cap_height;
      }
      break;
    case Metric::kChWidth:
      // Blink's ZeroWidth(), which every font has: 0.5em without a "0", and
      // the advance from top to bottom in upright vertical text.
      size = font.ZeroInlineSize();
      break;
    case Metric::kIcWidth:
      size = font.IdeographicAdvanceWidth();
      break;
    case Metric::kIcHeight:
      size = font.IdeographicAdvanceHeight();
      break;
  }
  const float aspect = size ? *size / font_size : 1.0f;
  return aspect == 0 ? std::nullopt : std::optional(aspect);
}

}  // namespace mitto
