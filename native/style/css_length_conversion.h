// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a CSS value computes to: pixels, a percentage, or a calculation that
// waits for what its percentages are of.
//
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.h
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
// Upstream: third_party/blink/renderer/core/css/css_numeric_literal_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc

#ifndef MITTO_STYLE_CSS_LENGTH_CONVERSION_H_
#define MITTO_STYLE_CSS_LENGTH_CONVERSION_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/style/length.h"

namespace mitto {

class CalculationValue;
class CssLengthResolver;

// Whether there is an anchor() or an anchor-size() in the value.
bool HasAnchorFunctions(const CssMathFunctionValue& value);
// Whether an anchor() or anchor-size() in `value` has nothing to stand for it,
// which makes the property invalid at computed-value time. `resolver` hears of
// the anchors, as the value is not converted if it is invalid.
bool HasInvalidAnchorFunctions(const CssPrimitiveValue& value,
                               const CssLengthResolver& resolver);
// Whether a function in the value asks the tree of its sheet: an anchor
// function, sibling-index() or sibling-count().
bool HasTreeFunctions(const CssMathFunctionValue& value);
// `value`, whose anchor functions are valid, with what those functions come to
// in their place, for one that is converted where another tree is asked.
scoped_refptr<const CssMathFunctionValue> ResolveTreeFunctions(
    const CssMathFunctionValue& value,
    const CssLengthResolver& resolver);

// `value` is a length, a percentage or a calculation of both, whose anchor
// functions are valid.
Length ConvertToLength(const CssPrimitiveValue& value,
                       const CssLengthResolver& resolver);

// `value`, of lengths and percentages, as layout will calculate it. A number or
// an angle in it counts as that many pixels.
scoped_refptr<const CalculationValue> ConvertToCalculationValue(
    const CssMathFunctionValue& value,
    const CssLengthResolver& resolver);

// `value`, a length that does not wait for layout, in pixels: as a fixed
// Length, a float or a double, or as an integer, 0 if it is out of T's range.
template <typename T>
T ComputeLength(const CssPrimitiveValue& value,
                const CssLengthResolver& resolver);
extern template Length ComputeLength(const CssPrimitiveValue& value,
                                     const CssLengthResolver& resolver);
extern template float ComputeLength(const CssPrimitiveValue& value,
                                    const CssLengthResolver& resolver);
extern template double ComputeLength(const CssPrimitiveValue& value,
                                     const CssLengthResolver& resolver);
extern template int ComputeLength(const CssPrimitiveValue& value,
                                  const CssLengthResolver& resolver);
extern template unsigned ComputeLength(const CssPrimitiveValue& value,
                                       const CssLengthResolver& resolver);
extern template int16_t ComputeLength(const CssPrimitiveValue& value,
                                      const CssLengthResolver& resolver);
extern template uint16_t ComputeLength(const CssPrimitiveValue& value,
                                       const CssLengthResolver& resolver);
extern template uint8_t ComputeLength(const CssPrimitiveValue& value,
                                      const CssLengthResolver& resolver);

int ComputeInteger(const CssPrimitiveValue& value,
                   const CssLengthResolver& resolver);
// Of a number, or of a percentage, whose 100% is 1.
double ComputeNumber(const CssPrimitiveValue& value,
                     const CssLengthResolver& resolver);
// 100 for 100%.
double ComputePercentage(const CssPrimitiveValue& value,
                         const CssLengthResolver& resolver);
double ComputeDegrees(const CssPrimitiveValue& value,
                      const CssLengthResolver& resolver);
// Also beyond the largest angle that a property can have.
double ComputeUnclampedDegrees(const CssPrimitiveValue& value,
                               const CssLengthResolver& resolver);
double ComputeSeconds(const CssPrimitiveValue& value,
                      const CssLengthResolver& resolver);
double ComputeDotsPerPixel(const CssPrimitiveValue& value,
                           const CssLengthResolver& resolver);

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_LENGTH_CONVERSION_H_
