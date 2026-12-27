// Copyright (C) 2003, 2006, 2009 Apple Inc. All rights reserved.
//               2006 Rob Buis <buis@kde.org>
// Copyright (C) 2007-2008 Torch Mobile, Inc.
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2003, 2006 Apple Computer, Inc.  All rights reserved.
//                     2006 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A path of Skia's, how far along it a point lies, which motion paths measure,
// whether a point is inside it, which hit tests ask, and its stroke with the
// bounds of that, which SVG asks for. Blink's Path also joins paths.
//
// Upstream: third_party/blink/renderer/platform/geometry/path.h
// Upstream: third_party/blink/renderer/platform/geometry/path.cc
// Upstream: third_party/blink/renderer/platform/geometry/skia_geometry_utils.h

#ifndef MITTO_GEOMETRY_PATH_H_
#define MITTO_GEOMETRY_PATH_H_

#include "base/containers/span.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathMeasure.h"
#include "third_party/skia/include/core/SkPathTypes.h"
#include "third_party/skia/include/core/SkScalar.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class AffineTransform;
class FloatRoundedRect;
struct StrokeData;

// Result structure from Path::PointAndNormalAtLength() (and similar).
struct PointAndTangent {
  gfx::PointF point;
  float tangent_in_degrees = 0;
};

class Path {
 public:
  Path();
  ~Path();

  Path(const Path&);
  Path(const SkPath&);  // NOLINT(google-explicit-constructor): as Blink's.
  Path& operator=(const Path&);
  bool operator==(const Path&) const;

  // Whether `point` is in what a fill of the path covers, by its fill type or
  // by another. Blink takes a WindRule for that one.
  bool Contains(const gfx::PointF& point) const;
  bool Contains(const gfx::PointF& point, SkPathFillType fill_type) const;
  // Whether that and the convex `quad` have a part in common, and not only an
  // edge or a corner. Blink asks whether Skia's Op() leaves anything of the two
  // with kIntersect_SkPathOp. Without Skia's path operations, this looks on
  // both sides of each piece of the outline that crosses the quad. So it can
  // miss a part that is thinner than 1/512 of the quad, or of the path's bounds
  // if they are smaller, which Op() finds.
  //
  // What is in one of `clip_outs` is not in the path. Blink takes it out before
  // with kDifference_SkPathOp.
  bool Intersects(const gfx::QuadF& quad,
                  base::span<const Path> clip_outs = {}) const;
  bool Intersects(const gfx::QuadF& quad, SkPathFillType fill_type) const;

  // The outline of what a stroke covers, whose curves are close enough to the
  // stroke's after `transform`.
  Path StrokePath(const StrokeData& stroke_data,
                  const AffineTransform& transform) const;
  bool StrokeContains(const gfx::PointF& point,
                      const StrokeData& stroke_data,
                      const AffineTransform& transform) const;

  // Those of its points, among them the ones that a curve only bends towards.
  gfx::RectF BoundingRect() const;
  // Those of the outline itself.
  gfx::RectF TightBoundingRect() const;
  // Those of what a stroke of it covers.
  gfx::RectF StrokeBoundingRect(const StrokeData& stroke_data) const;

  float length() const;
  gfx::PointF PointAtLength(float length) const;
  PointAndTangent PointAndNormalAtLength(float length) const;

  // Helper for computing a sequence of positions and normals (normal angles) on
  // a path. The best possible access pattern will be one where the |length|
  // value is strictly increasing. For other access patterns, performance will
  // vary depending on curvature and number of segments, but should never be
  // worse than that of the state-less method on Path.
  class PositionCalculator {
   public:
    explicit PositionCalculator(const Path&);
    PositionCalculator(const PositionCalculator&) = delete;
    PositionCalculator& operator=(const PositionCalculator&) = delete;

    PointAndTangent PointAndNormalAtLength(float length);

   private:
    SkPath path_;
    SkPathMeasure path_measure_;
    SkScalar accumulated_length_;
  };

  bool IsEmpty() const;
  bool IsClosed() const;
  // Whether it is one straight line and nothing else.
  bool IsLine() const;

  const SkPath& GetSkPath() const { return path_; }

  // Helpers for constructing common shapes.
  static Path MakeRect(const gfx::RectF&);
  static Path MakeRoundedRect(const FloatRoundedRect&);
  static Path MakeEllipse(const gfx::PointF& center,
                          float radius_x,
                          float radius_y);

 private:
  // The same with curves that are as close to the stroke's as a scale of
  // `stroke_precision` asks for.
  SkPath StrokePath(const StrokeData& stroke_data,
                    float stroke_precision) const;

  SkPath path_;
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_PATH_H_
