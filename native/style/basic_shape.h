// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// The shapes of clip-path, shape-outside, offset-path and their like, such as
// circle(): https://drafts.csswg.org/css-shapes/#basic-shape-functions
//
// Upstream: third_party/blink/renderer/core/css/basic_shape_functions.h

#ifndef MITTO_STYLE_BASIC_SHAPE_H_
#define MITTO_STYLE_BASIC_SHAPE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class StyleResolverState;

// Whether the value is one of the functions that make a shape.
bool IsBasicShape(const CssValue& value);

// The computed value of such a function. Blink has a class for each, which its
// painting takes the shape's outline from, and makes the value of that.
scoped_refptr<const CssValue> ComputeBasicShape(StyleResolverState& state,
                                                const CssValue& shape);

// The same with its lengths times the zoom, as Blink's classes keep them for
// layout. A path() is the same in both: Blink zooms its path where it is used.
scoped_refptr<const CssValue> ComputeZoomedBasicShape(StyleResolverState& state,
                                                      const CssValue& shape);

// `value`, a computed one, without what an animation leaves in a shape beside
// its text: a center that nobody wrote, and what an arc has on top of its
// radii. Blink's computed values have neither, so that an element that inherits
// one of them at another zoom has neither.
scoped_refptr<const CssValue> WithoutImpliedShapeParts(const CssValue& value);

}  // namespace mitto

#endif  // MITTO_STYLE_BASIC_SHAPE_H_
