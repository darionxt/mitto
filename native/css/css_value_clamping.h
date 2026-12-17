// Copyright (C) 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2012 Apple Inc. All rights
// reserved.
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
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a calculated value is held to what a computed value can be.
//
// Upstream: third_party/blink/renderer/platform/wtf/math_extras.h
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
// Upstream: third_party/blink/renderer/core/css/css_value_clamping_utils.h
// Upstream: third_party/blink/renderer/core/css/css_value_clamping_utils.cc

#ifndef MITTO_CSS_CSS_VALUE_CLAMPING_H_
#define MITTO_CSS_CSS_VALUE_CLAMPING_H_

#include <algorithm>
#include <cmath>
#include <limits>

namespace mitto {

// ClampTo<float>(): the nearest float that is finite, or NaN.
// base::saturated_cast() gives infinity for what is too large.
constexpr float ClampToFloat(double value) {
  if (value >= std::numeric_limits<float>::max()) {
    return std::numeric_limits<float>::max();
  }
  if (value <= std::numeric_limits<float>::lowest()) {
    return std::numeric_limits<float>::lowest();
  }
  return static_cast<float>(value);
}

// https://drafts.csswg.org/css-values-4/#top-level-calculation
template <typename T>
T CensorNaN(T value) {
  return std::isnan(value) ? 0 : value;
}

// Finite, as a computed number, length or time is.
inline double ClampCssNumber(double value) {
  return std::clamp(CensorNaN(value), std::numeric_limits<double>::lowest(),
                    std::numeric_limits<double>::max());
}

// In degrees, up to the largest whole turns that a double holds exactly.
inline double ClampCssAngle(double value) {
  constexpr double kMaxAngle = 2867080569122160;
  return std::clamp(CensorNaN(value), -kMaxAngle, kMaxAngle);
}

// In pixels, within what a LayoutUnit holds with some room to round.
inline float ClampToCssLengthRange(double value) {
  constexpr float kMinLength =
      static_cast<float>(std::numeric_limits<int>::min() / 64 + 2);
  constexpr float kMaxLength =
      static_cast<float>(std::numeric_limits<int>::max() / 64 - 2);
  return static_cast<float>(
      std::clamp<double>(CensorNaN(value), kMinLength, kMaxLength));
}

}  // namespace mitto

#endif  // MITTO_CSS_CSS_VALUE_CLAMPING_H_
