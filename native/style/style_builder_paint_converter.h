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
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// What the values of backgrounds, filters, shapes, transforms and SVG's paint
// are in a computed style. Each function takes the values that its properties
// parse to, and no keyword that every property has.
//
// Where a style holds a CssValue, that is the property's computed value with
// its lengths in pixels without the zoom, and null for none.
//
// Upstream: third_party/blink/renderer/core/css/resolver/filter_operation_resolver.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc

#ifndef MITTO_STYLE_STYLE_BUILDER_PAINT_CONVERTER_H_
#define MITTO_STYLE_STYLE_BUILDER_PAINT_CONVERTER_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

class StyleResolverState;

}  // namespace mitto

namespace mitto::style_builder_converter {

// Positions.

LengthPoint ConvertPosition(StyleResolverState& state, const CssValue& value);
LengthPoint ConvertPositionOrAuto(StyleResolverState& state,
                                  const CssValue& value);
// Also of normal, which Length::None() stands for.
LengthPoint ConvertOffsetPosition(StyleResolverState& state,
                                  const CssValue& value);

// Shapes.

scoped_refptr<const CssValue> ConvertBorderShape(StyleResolverState& state,
                                                 const CssValue& value);
scoped_refptr<const CssValue> ConvertClipPath(StyleResolverState& state,
                                              const CssValue& value);
// Null for a shape that view boxes do not take.
scoped_refptr<const CssValue> ConvertObjectViewBox(StyleResolverState& state,
                                                   const CssValue& value);
scoped_refptr<const CssValue> ConvertOffsetPath(StyleResolverState& state,
                                                const CssValue& value);
scoped_refptr<const CssValue> ConvertPathOrNone(StyleResolverState& state,
                                                const CssValue& value);
scoped_refptr<const ShapeValue> ConvertShapeValue(StyleResolverState& state,
                                                  const CssValue& value);

// Transforms.

StyleOffsetRotation ConvertOffsetRotate(StyleResolverState& state,
                                        const CssValue& value);
// -1 for none.
float ConvertPerspective(StyleResolverState& state, const CssValue& value);
scoped_refptr<const SharedTransformOperation> ConvertRotate(
    StyleResolverState& state,
    const CssValue& value);
scoped_refptr<const SharedTransformOperation> ConvertScale(
    StyleResolverState& state,
    const CssValue& value);
TransformOperations ConvertTransformOperations(StyleResolverState& state,
                                               const CssValue& value);
TransformOrigin ConvertTransformOrigin(StyleResolverState& state,
                                       const CssValue& value);
scoped_refptr<const SharedTransformOperation> ConvertTranslate(
    StyleResolverState& state,
    const CssValue& value);

// Painting.

scoped_refptr<const StyleReflection> ConvertBoxReflect(
    StyleResolverState& state,
    const CssValue& value);
DynamicRangeLimit ConvertDynamicRangeLimit(StyleResolverState& state,
                                           const CssValue& value);
FilterOperations ConvertFilterOperations(StyleResolverState& state,
                                         const CssValue& value);
RespectImageOrientationEnum ConvertImageOrientation(StyleResolverState& state,
                                                    const CssValue& value);

// SVG.

// What a url() names, such as a marker.
scoped_refptr<const CssValue> ConvertElementReference(StyleResolverState& state,
                                                      const CssValue& value);
EPaintOrder ConvertPaintOrder(StyleResolverState& state, const CssValue& value);
scoped_refptr<const CssValue> ConvertStrokeDasharray(StyleResolverState& state,
                                                     const CssValue& value);
SvgPaint ConvertSVGPaint(StyleResolverState& state, const CssValue& value);
// Without the zoom, which the strokes of SVG take another way.
Length ConvertUnzoomedLength(StyleResolverState& state, const CssValue& value);

}  // namespace mitto::style_builder_converter

#endif  // MITTO_STYLE_STYLE_BUILDER_PAINT_CONVERTER_H_
