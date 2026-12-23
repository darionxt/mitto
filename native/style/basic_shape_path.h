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
//
// The outline of a computed basic shape in a box, which a motion path follows.
// Blink's BasicShape classes have it as GetPath() and GetPathFromCenter(); here
// the shapes stay the values that style computes, which basic_shape.h makes.
//
// Upstream: third_party/blink/renderer/core/style/basic_shapes.h
// Upstream: third_party/blink/renderer/core/style/basic_shapes.cc

#ifndef MITTO_STYLE_BASIC_SHAPE_PATH_H_
#define MITTO_STYLE_BASIC_SHAPE_PATH_H_

#include <optional>

#include "mitto/geometry/path.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class CssValue;

// Of circle(), ellipse(), polygon() and inset(), which rect() and xywh()
// compute to, with lengths of a style of `zoom`, in `bounding_box`. nullopt for
// path(), shape() and ray(), which have no outline here yet.
std::optional<Path> GetBasicShapePath(const CssValue& shape,
                                      const gfx::RectF& bounding_box,
                                      float zoom);

// Whether GetBasicShapePath() has an outline of `shape`.
bool HasBasicShapePath(const CssValue& shape);

// Whether a circle() or an ellipse() gives its center: one that doesn't takes
// the center from what uses it, such as offset-position.
bool BasicShapeHasExplicitCenter(const CssValue& shape);

// A circle's or an ellipse's outline around `center`, which is in
// `bounding_box`.
Path GetBasicShapePathFromCenter(const CssValue& shape,
                                 const gfx::PointF& center,
                                 const gfx::RectF& bounding_box,
                                 float zoom);

}  // namespace mitto

#endif  // MITTO_STYLE_BASIC_SHAPE_PATH_H_
