// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What builds a Path: the moves, lines, arcs and closed shapes that motion
// paths take their basic shapes from. Blink's builder also adds curves,
// contoured rects, other paths and transforms, which come here with what
// needs them.
//
// Upstream: third_party/blink/renderer/platform/geometry/path_builder.h
// Upstream: third_party/blink/renderer/platform/geometry/path_builder.cc

#ifndef MITTO_GEOMETRY_PATH_BUILDER_H_
#define MITTO_GEOMETRY_PATH_BUILDER_H_

#include "mitto/geometry/path.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class FloatRoundedRect;

class PathBuilder {
 public:
  PathBuilder();
  PathBuilder(const PathBuilder&) = delete;
  PathBuilder& operator=(const PathBuilder&) = delete;
  ~PathBuilder();

  // Construct a path from the accumulated path data, and reset internal state.
  Path Finalize();

  bool IsEmpty() const { return builder_.isEmpty(); }

  PathBuilder& MoveTo(const gfx::PointF&);
  PathBuilder& Close();

  // These methods append to the current subpath (contour).
  PathBuilder& LineTo(const gfx::PointF&);
  PathBuilder& ArcTo(const gfx::PointF& p1,
                     const gfx::PointF& p2,
                     float radius);

  // These methods finalize the current subpath and add a new one.
  PathBuilder& AddRect(const gfx::RectF& rect);
  PathBuilder& AddRoundedRect(const FloatRoundedRect&, bool clockwise = true);
  PathBuilder& AddEllipse(const gfx::PointF& center,
                          float radius_x,
                          float radius_y);

 private:
  SkPathBuilder builder_;
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_PATH_BUILDER_H_
