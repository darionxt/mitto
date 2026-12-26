// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What builds a Path: the moves, lines, curves, arcs and closed shapes that
// basic shapes are made of, and the corners of boxes. Blink's builder also adds
// other paths, which come here with what needs them.
//
// Upstream: third_party/blink/renderer/platform/geometry/path_builder.h
// Upstream: third_party/blink/renderer/platform/geometry/path_builder.cc

#ifndef MITTO_GEOMETRY_PATH_BUILDER_H_
#define MITTO_GEOMETRY_PATH_BUILDER_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/contoured_rect.h"
#include "mitto/geometry/path.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPathTypes.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class FloatRoundedRect;

class PathBuilder {
 public:
  PathBuilder();
  // Goes on from the path.
  explicit PathBuilder(const Path& path);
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
  PathBuilder& QuadTo(const gfx::PointF& ctrl, const gfx::PointF& pt);
  PathBuilder& CubicTo(const gfx::PointF& ctrl1,
                       const gfx::PointF& ctrl2,
                       const gfx::PointF& pt);
  PathBuilder& ArcTo(const gfx::PointF&,
                     float radius_x,
                     float radius_y,
                     float x_rotate,
                     bool large_arc,
                     bool sweep);
  PathBuilder& ArcTo(const gfx::PointF& p1,
                     const gfx::PointF& p2,
                     float radius);
  // A line to where the corner starts, and its curve.
  PathBuilder& AddCorner(const ContouredRect::Corner& corner);

  // These methods finalize the current subpath and add a new one.
  PathBuilder& AddRect(const gfx::RectF& rect);
  PathBuilder& AddRoundedRect(const FloatRoundedRect&, bool clockwise = true);
  PathBuilder& AddEllipse(const gfx::PointF& center,
                          float radius_x,
                          float radius_y);

  // Which parts of a path that crosses itself are inside it, the winding ones
  // unless set. Blink's SetWindRule().
  PathBuilder& SetFillType(SkPathFillType fill_type);
  // Of what the builder has so far.
  PathBuilder& Transform(const SkMatrix& transform);
  PathBuilder& Transform(const AffineTransform& transform);

 private:
  SkPathBuilder builder_;
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_PATH_BUILDER_H_
