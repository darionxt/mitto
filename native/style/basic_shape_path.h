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
// Copyright 2016 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
//
// The outline of a computed basic shape in a box, which a motion path follows
// and clip-path clips to. Blink's BasicShape classes have it as GetPath() and
// GetPathFromCenter(); here the shapes stay the values that style computes,
// which basic_shape.h makes.
//
// Upstream: third_party/blink/renderer/core/style/basic_shapes.h
// Upstream: third_party/blink/renderer/core/style/basic_shapes.cc
// Upstream: third_party/blink/renderer/core/style/style_path.h
// Upstream: third_party/blink/renderer/core/style/style_path.cc
// Upstream: third_party/blink/renderer/core/style/style_shape.h
// Upstream: third_party/blink/renderer/core/style/style_shape.cc

#ifndef MITTO_STYLE_BASIC_SHAPE_PATH_H_
#define MITTO_STYLE_BASIC_SHAPE_PATH_H_

#include <optional>

#include "mitto/css/svg_path.h"
#include "mitto/geometry/path.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class CssPathValue;
class CssValue;

// Of a shape with lengths of a style of `zoom`, in `bounding_box`, where rect()
// and xywh() are the inset() that they compute to. nullopt for ray(), which
// has none.
std::optional<Path> GetBasicShapePath(const CssValue& shape,
                                      const gfx::RectF& bounding_box,
                                      float zoom);

// The outline of a path() as it is written, in pixels of a zoom of 1.
Path GetUnzoomedPath(const CssPathValue& path);
// That of the data of a path, which a fill covers where any part of it goes
// around.
Path GetUnzoomedPath(const SvgPath& path);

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
