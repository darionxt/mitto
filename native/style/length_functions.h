// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2011 Rik Cabanier (cabanier@adobe.com)
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2012 Motorola Mobility, Inc. All rights reserved.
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
// Copyright (c) 2012, Google Inc. All rights reserved.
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
// What a length is in pixels once the size that its percentages are of is
// known.
//
// Upstream: third_party/blink/renderer/platform/geometry/length_functions.h
// Upstream: third_party/blink/renderer/platform/geometry/length_functions.cc

#ifndef MITTO_STYLE_LENGTH_FUNCTIONS_H_
#define MITTO_STYLE_LENGTH_FUNCTIONS_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

// What layout makes of a size: a LayoutUnit holds 64ths of a pixel and leaves
// out the rest.
inline float TruncateToLayoutUnit(float pixels) {
  return LayoutUnit(pixels).ToFloat();
}

// All of `maximum_value` for auto and stretch. `length` is no other keyword.
float FloatValueForLength(const Length& length,
                          float maximum_value,
                          const EvaluationInput& input = {});

// The same in layout's units. `length` is no keyword but auto and stretch, for
// which the minimum is 0 and the value all of `maximum_value`.
LayoutUnit MinimumValueForLength(const Length& length,
                                 LayoutUnit maximum_value,
                                 const EvaluationInput& input = {});
LayoutUnit ValueForLength(const Length& length,
                          LayoutUnit maximum_value,
                          const EvaluationInput& input = {});

gfx::SizeF SizeForLengthSize(const LengthSize& length_size,
                             const gfx::SizeF& box_size);
gfx::PointF PointForLengthPoint(const LengthPoint& length_point,
                                const gfx::SizeF& box_size);

}  // namespace mitto

#endif  // MITTO_STYLE_LENGTH_FUNCTIONS_H_
