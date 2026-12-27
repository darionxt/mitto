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

#include "mitto/geometry/path.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/stack_allocated.h"
#include "base/numerics/angle_conversions.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/dash_path.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/geometry/stroke_data.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPathTypes.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkRect.h"
#include "third_party/skia/include/core/SkSpan.h"
#include "third_party/skia/include/core/SkStrokeRec.h"
#include "ui/gfx/geometry/skia_conversions.h"

namespace mitto {

namespace {

// skia_geometry_utils.h's ClampNonFiniteToZero().
float ClampNonFiniteToZero(float f) {
  return std::isfinite(f) ? f : 0;
}

std::optional<PointAndTangent> CalculatePointAndNormalOnPath(
    SkPathMeasure& measure,
    float& contour_start,
    float length) {
  do {
    const float contour_end = contour_start + measure.getLength();
    if (length <= contour_end) {
      SkVector tangent;
      SkPoint position;

      const float pos_in_contour = length - contour_start;
      if (measure.getPosTan(pos_in_contour, &position, &tangent)) {
        PointAndTangent result;
        result.point = gfx::SkPointToPointF(position);
        result.tangent_in_degrees =
            base::RadToDeg(SkScalarATan2(tangent.fY, tangent.fX));
        return result;
      }
    }
    contour_start = contour_end;
  } while (measure.nextContour());
  return std::nullopt;
}

struct DoublePoint {
  double x;
  double y;
};

DoublePoint DoublePointOf(const SkPoint& point) {
  return {.x = point.x(), .y = point.y()};
}

DoublePoint DoublePointOf(const gfx::PointF& point) {
  return {.x = ClampNonFiniteToZero(point.x()),
          .y = ClampNonFiniteToZero(point.y())};
}

DoublePoint Between(const DoublePoint& a, const DoublePoint& b, double t) {
  return {.x = std::lerp(a.x, b.x, t), .y = std::lerp(a.y, b.y, t)};
}

double CrossProduct(const DoublePoint& origin,
                    const DoublePoint& a,
                    const DoublePoint& b) {
  return (a.x - origin.x) * (b.y - origin.y) -
         (a.y - origin.y) * (b.x - origin.x);
}

double Distance(const DoublePoint& a, const DoublePoint& b) {
  return std::hypot(b.x - a.x, b.y - a.y);
}

// The distance to the nearest point between `a` and `b`.
double DistanceToLine(const DoublePoint& point,
                      const DoublePoint& a,
                      const DoublePoint& b) {
  const double x = b.x - a.x;
  const double y = b.y - a.y;
  const double squared_length = x * x + y * y;
  if (squared_length == 0) {
    return Distance(point, a);
  }
  const double t = ((point.x - a.x) * x + (point.y - a.y) * y) / squared_length;
  return Distance(point, Between(a, b, std::clamp(t, 0.0, 1.0)));
}

// Path::Intersects(). The outlines cut the quad into parts, and each part is
// all in the path and outside of the clip-outs, or not at all. So one point of
// each part tells: the quad's center where no outline goes through the quad,
// and else, on both sides of each line and between each two places where others
// cross it, the point halfway to what comes next. All of that is relative to a
// corner of what the bounds have in common, as floats have few digits left for
// a small part that is far from 0,0.
class PathQuadOverlap {
  STACK_ALLOCATED();

 public:
  PathQuadOverlap(const SkPath& path,
                  const gfx::QuadF& quad,
                  base::span<const Path> clip_outs) {
    const std::array<DoublePoint, 4> corners = {
        DoublePointOf(quad.p1()), DoublePointOf(quad.p2()),
        DoublePointOf(quad.p3()), DoublePointOf(quad.p4())};
    const auto [left, right] =
        std::ranges::minmax(corners, {}, &DoublePoint::x);
    const auto [top, bottom] =
        std::ranges::minmax(corners, {}, &DoublePoint::y);
    const SkRect& bounds = path.getBounds();
    if (!path.isFinite() || bounds.isEmpty() || right.x <= bounds.left() ||
        bounds.right() <= left.x || bottom.y <= bounds.top() ||
        bounds.bottom() <= top.y) {
      return;
    }
    origin_ = {.x = std::max<double>(left.x, bounds.left()),
               .y = std::max<double>(top.y, bounds.top())};
    for (size_t i = 0; i < corners.size(); ++i) {
      corners_[i] = {.x = corners[i].x - origin_.x,
                     .y = corners[i].y - origin_.y};
    }
    path_ = FromOrigin(path);
    for (const Path& clip_out : clip_outs) {
      if (std::optional<SkPath> moved = FromOrigin(clip_out.GetSkPath())) {
        clip_outs_.push_back(*std::move(moved));
      }
    }
    const double doubled_area =
        CrossProduct(corners_[0], corners_[1], corners_[2]) +
        CrossProduct(corners_[0], corners_[2], corners_[3]);
    is_clockwise_ = doubled_area > 0;
    double longest_side = 0;
    for (size_t i = 0; i < corners_.size(); ++i) {
      longest_side =
          std::max(longest_side, Distance(corners_[i], CornerAfter(i)));
    }
    if (longest_side > 0) {
      min_space_ = std::min<double>({std::abs(doubled_area) / 2 / longest_side,
                                     bounds.width(), bounds.height()}) /
                   2048;
    }
  }

  bool Exists() {
    if (min_space_ == 0 || !path_) {
      return false;
    }
    if (IsInPathOnly(Between(Between(corners_[0], corners_[1], 0.5),
                             Between(corners_[2], corners_[3], 0.5), 0.5))) {
      return true;
    }
    AddOutline(*path_);
    for (const SkPath& clip_out : clip_outs_) {
      AddOutline(clip_out);
    }
    return std::ranges::any_of(
        lines_, [this](const Line& line) { return IsBeside(line); });
  }

 private:
  using Conic = std::array<DoublePoint, 3>;
  using Cubic = std::array<DoublePoint, 4>;
  struct Line {
    DoublePoint start;
    DoublePoint end;
  };

  // Enough for a curve of a million pixels to be flat to 1/8192 of one.
  static constexpr int kMaxSplits = 17;

  // Null for a path with a point that is not finite.
  std::optional<SkPath> FromOrigin(const SkPath& path) const {
    if (!path.isFinite()) {
      return std::nullopt;
    }
    return path.tryMakeOffset(static_cast<float>(-origin_.x),
                              static_cast<float>(-origin_.y));
  }

  void AddOutline(const SkPath& path) {
    SkPath::Iter pieces(path, /*forceClose=*/true);
    while (const std::optional<SkPath::IterRec> piece = pieces.next()) {
      AddPiece(*piece);
    }
  }

  void AddPiece(const SkPath::IterRec& piece) {
    const SkSpan<const SkPoint> points = piece.fPoints;
    switch (piece.fVerb) {
      case SkPathVerb::kMove:
      case SkPathVerb::kClose:
        return;
      case SkPathVerb::kLine:
        AddLine(DoublePointOf(points[0]), DoublePointOf(points[1]));
        return;
      case SkPathVerb::kQuad:
      case SkPathVerb::kConic:
        AddConic({DoublePointOf(points[0]), DoublePointOf(points[1]),
                  DoublePointOf(points[2])},
                 piece.fVerb == SkPathVerb::kConic ? piece.conicWeight() : 1,
                 kMaxSplits);
        return;
      case SkPathVerb::kCubic:
        AddCubic({DoublePointOf(points[0]), DoublePointOf(points[1]),
                  DoublePointOf(points[2]), DoublePointOf(points[3])},
                 kMaxSplits);
        return;
    }
  }

  // Splits the curve until its line is as good, as it is when no control point
  // is far from it, but for the parts that are beyond a side of the quad, as
  // their control points are. A quadratic curve is a conic with a weight of 1.
  void AddConic(const Conic& curve, double weight, int splits) {
    if (IsBeyondSide(curve)) {
      return;
    }
    if (splits == 0 || IsFlat(DistanceToLine(curve[1], curve[0], curve[2]))) {
      AddLine(curve[0], curve[2]);
      return;
    }
    const double part = weight / (1 + weight);
    const DoublePoint before = Between(curve[0], curve[1], part);
    const DoublePoint after = Between(curve[2], curve[1], part);
    const DoublePoint middle = Between(before, after, 0.5);
    const double weight_of_half = std::sqrt((1 + weight) / 2);
    AddConic({curve[0], before, middle}, weight_of_half, splits - 1);
    AddConic({middle, after, curve[2]}, weight_of_half, splits - 1);
  }

  void AddCubic(const Cubic& curve, int splits) {
    if (IsBeyondSide(curve)) {
      return;
    }
    if (splits == 0 ||
        IsFlat(std::max(DistanceToLine(curve[1], curve[0], curve[3]),
                        DistanceToLine(curve[2], curve[0], curve[3])))) {
      AddLine(curve[0], curve[3]);
      return;
    }
    const DoublePoint ab = Between(curve[0], curve[1], 0.5);
    const DoublePoint bc = Between(curve[1], curve[2], 0.5);
    const DoublePoint cd = Between(curve[2], curve[3], 0.5);
    const DoublePoint abc = Between(ab, bc, 0.5);
    const DoublePoint bcd = Between(bc, cd, 0.5);
    const DoublePoint middle = Between(abc, bcd, 0.5);
    AddCubic({curve[0], ab, abc, middle}, splits - 1);
    AddCubic({middle, bcd, cd, curve[3]}, splits - 1);
  }

  bool IsBeyondSide(base::span<const DoublePoint> curve) const {
    for (size_t i = 0; i < corners_.size(); ++i) {
      if (std::ranges::all_of(curve, [&](const DoublePoint& point) {
            return DistanceInside(i, point) < 0;
          })) {
        return true;
      }
    }
    return false;
  }

  // Whether a curve that is nowhere further than `distance` from its line can
  // be taken for it.
  bool IsFlat(double distance) const { return distance <= min_space_ / 4; }

  // Adds what the quad has of it.
  void AddLine(const DoublePoint& a, const DoublePoint& b) {
    double start = 0;
    double end = 1;
    for (size_t i = 0; i < corners_.size(); ++i) {
      const double from = DistanceInside(i, a);
      const double to = DistanceInside(i, b);
      if (from < 0 && to < 0) {
        return;
      }
      if (from < 0) {
        start = std::max(start, from / (from - to));
      } else if (to < 0) {
        end = std::min(end, from / (from - to));
      }
    }
    if (start < end) {
      lines_.push_back(
          {.start = Between(a, b, start), .end = Between(a, b, end)});
    }
  }

  // Whether a part beside the line, between two of the places where others
  // cross it, is in the path only.
  bool IsBeside(const Line& line) const {
    std::vector<double> crossings = {0, 1};
    for (const Line& other : lines_) {
      const double from = CrossProduct(other.start, other.end, line.start);
      const double to = CrossProduct(other.start, other.end, line.end);
      if ((from < 0) != (to < 0) && Crosses(other, line.start, line.end)) {
        crossings.push_back(from / (from - to));
      }
    }
    std::ranges::sort(crossings);
    for (size_t i = 1; i < crossings.size(); ++i) {
      const DoublePoint start = Between(line.start, line.end, crossings[i - 1]);
      const DoublePoint end = Between(line.start, line.end, crossings[i]);
      const double length = Distance(start, end);
      if (length == 0) {
        continue;
      }
      const DoublePoint middle = Between(start, end, 0.5);
      const double x = (start.y - end.y) / length;
      const double y = (end.x - start.x) / length;
      if (IsInPathOnlyBeside(middle, {.x = middle.x + x, .y = middle.y + y}) ||
          IsInPathOnlyBeside(middle, {.x = middle.x - x, .y = middle.y - y})) {
        return true;
      }
    }
    return false;
  }

  // Whether the line has a point of the endless one through `a` and `b`.
  static bool Crosses(const Line& line,
                      const DoublePoint& a,
                      const DoublePoint& b) {
    const double start = CrossProduct(a, b, line.start);
    const double end = CrossProduct(a, b, line.end);
    return !(start < 0 && end < 0) && !(start > 0 && end > 0);
  }

  // Whether the part that begins at `place`, on a line, is in the path only.
  // `next` is where one gets by a step of 1 away from the line. A line that is
  // as good as at `place` goes along with that one.
  bool IsInPathOnlyBeside(const DoublePoint& place,
                          const DoublePoint& next) const {
    double space = std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < corners_.size(); ++i) {
      const double here = DistanceInside(i, place);
      const double there = DistanceInside(i, next);
      if (there < here) {
        space = std::min(space, here / (here - there));
      }
    }
    if (space <= min_space_) {
      return false;
    }
    for (const Line& line : lines_) {
      if (!Crosses(line, place, next)) {
        continue;
      }
      const double here = CrossProduct(line.start, line.end, place);
      const double there = CrossProduct(line.start, line.end, next);
      if (here == there) {
        continue;
      }
      const double steps = here / (here - there);
      if (steps > min_space_) {
        space = std::min(space, steps);
      }
    }
    return IsInPathOnly(Between(place, next, space / 2));
  }

  // Whether the point in the quad is in the path and in no clip-out.
  bool IsInPathOnly(const DoublePoint& point) const {
    const auto rounded =
        SkPoint::Make(static_cast<float>(point.x), static_cast<float>(point.y));
    // In a long and thin quad, that can be on a side. One without a length has
    // every point on it.
    for (size_t i = 0; i < corners_.size(); ++i) {
      if (DistanceInside(i, DoublePointOf(rounded)) <= 0 &&
          Distance(corners_[i], CornerAfter(i)) > 0) {
        return false;
      }
    }
    return path_->contains(rounded) &&
           std::ranges::none_of(clip_outs_, [&](const SkPath& clip_out) {
             return clip_out.contains(rounded);
           });
  }

  // How far `point` is inside the side of the quad after corner `i`, in units
  // of its own, and less than 0 outside.
  double DistanceInside(size_t i, const DoublePoint& point) const {
    const double cross = CrossProduct(corners_[i], CornerAfter(i), point);
    return is_clockwise_ ? cross : -cross;
  }

  const DoublePoint& CornerAfter(size_t i) const {
    return corners_[(i + 1) % corners_.size()];
  }

  DoublePoint origin_ = {};
  std::array<DoublePoint, 4> corners_ = {};
  std::optional<SkPath> path_;
  std::vector<SkPath> clip_outs_;
  bool is_clockwise_ = false;
  // The least space beside a line to look for a part in: 1/2048 of how thick
  // the quad is, or of the path's bounds if they are smaller, as a projected
  // quad can be endless. 0 without an area. A convex part has at least half as
  // much space beside the middle of its line as anywhere beside it.
  double min_space_ = 0;
  // What the quad has of the outlines.
  std::vector<Line> lines_;
};

}  // namespace

Path::Path() = default;

Path::Path(const Path& other) = default;

Path::Path(const SkPath& other) : path_(other) {}

Path::~Path() = default;

Path& Path::operator=(const Path&) = default;

bool Path::operator==(const Path& other) const {
  return path_ == other.path_;
}

bool Path::Contains(const gfx::PointF& point) const {
  if (!std::isfinite(point.x()) || !std::isfinite(point.y())) {
    return false;
  }
  return path_.contains(point.x(), point.y());
}

bool Path::Contains(const gfx::PointF& point, SkPathFillType fill_type) const {
  return path_.getFillType() == fill_type
             ? Contains(point)
             : Path(path_.makeFillType(fill_type)).Contains(point);
}

bool Path::Intersects(const gfx::QuadF& quad,
                      base::span<const Path> clip_outs) const {
  return PathQuadOverlap(path_, quad, clip_outs).Exists();
}

bool Path::Intersects(const gfx::QuadF& quad, SkPathFillType fill_type) const {
  return path_.getFillType() == fill_type
             ? Intersects(quad)
             : Path(path_.makeFillType(fill_type)).Intersects(quad);
}

Path Path::StrokePath(const StrokeData& stroke_data,
                      const AffineTransform& transform) const {
  const double scale =
      std::sqrt(std::max(transform.XScaleSquared(), transform.YScaleSquared()));
  // ClampTo<float>().
  const auto stroke_precision = static_cast<float>(
      std::min<double>(scale, std::numeric_limits<float>::max()));
  return StrokePath(stroke_data, stroke_precision);
}

bool Path::StrokeContains(const gfx::PointF& point,
                          const StrokeData& stroke_data,
                          const AffineTransform& transform) const {
  return StrokePath(stroke_data, transform).Contains(point);
}

gfx::RectF Path::BoundingRect() const {
  return gfx::SkRectToRectF(path_.getBounds());
}

gfx::RectF Path::TightBoundingRect() const {
  return gfx::SkRectToRectF(path_.computeTightBounds());
}

gfx::RectF Path::StrokeBoundingRect(const StrokeData& stroke_data) const {
  // Skia stroke resolution scale for reduced-precision requirements.
  constexpr float kStrokePrecision = 0.3f;
  return gfx::SkRectToRectF(
      StrokePath(stroke_data, kStrokePrecision).computeTightBounds());
}

SkPath Path::StrokePath(const StrokeData& stroke_data,
                        float stroke_precision) const {
  // skpathutils::FillPathWithPaint() of cc::PaintFlags::getFillPath().
  if (!path_.isFinite()) {
    return SkPath();
  }
  SkStrokeRec stroke(SkStrokeRec::kHairline_InitStyle);
  stroke.setStrokeStyle(stroke_data.thickness);
  stroke.setStrokeParams(stroke_data.line_cap, stroke_data.line_join,
                         stroke_data.miter_limit);
  // SkMatrixPriv::ComputeResScaleForStroking().
  stroke.setResScale(stroke_precision > 0 && std::isfinite(stroke_precision)
                         ? stroke_precision
                         : 1);
  SkPathBuilder dashes;
  const SkPath source = DashPath(path_, stroke_data.dashes,
                                 stroke_data.dash_offset, stroke, dashes)
                            ? dashes.detach()
                            : path_;
  // A stroke of no width is a hairline, which is the path itself, as the areas
  // are that the dashes of a line cover.
  SkPathBuilder builder;
  const SkPath stroke_path =
      stroke.applyToPath(&builder, source) ? builder.detach() : source;
  return stroke_path.isFinite() ? stroke_path : SkPath();
}

float Path::length() const {
  float length = 0;
  SkPathMeasure measure(path_, false);

  do {
    length += measure.getLength();
  } while (measure.nextContour());

  return length;
}

gfx::PointF Path::PointAtLength(float length) const {
  return PointAndNormalAtLength(length).point;
}

PointAndTangent Path::PointAndNormalAtLength(float length) const {
  SkPathMeasure measure(path_, false);
  float start = 0;
  if (std::optional<PointAndTangent> result = CalculatePointAndNormalOnPath(
          measure, start, ClampNonFiniteToZero(length))) {
    return *result;
  }
  return {gfx::SkPointToPointF(path_.getPoint(0)), 0};
}

Path::PositionCalculator::PositionCalculator(const Path& path)
    : path_(path.GetSkPath()),
      path_measure_(path.GetSkPath(), false),
      accumulated_length_(0) {}

PointAndTangent Path::PositionCalculator::PointAndNormalAtLength(float length) {
  length = ClampNonFiniteToZero(length);
  if (length >= 0) {
    if (length < accumulated_length_) {
      // Reset path measurer to rewind (and restart from 0).
      path_measure_.setPath(&path_, false);
      accumulated_length_ = 0;
    }

    std::optional<PointAndTangent> result = CalculatePointAndNormalOnPath(
        path_measure_, accumulated_length_, length);
    if (result) {
      return *result;
    }
  }
  return {gfx::SkPointToPointF(path_.getPoint(0)), 0};
}

bool Path::IsEmpty() const {
  return path_.isEmpty();
}

bool Path::IsClosed() const {
  return path_.isLastContourClosed();
}

bool Path::IsLine() const {
  return path_.isLine(nullptr);
}

Path Path::MakeRect(const gfx::RectF& rect) {
  return PathBuilder().AddRect(rect).Finalize();
}

Path Path::MakeRoundedRect(const FloatRoundedRect& rrect) {
  return PathBuilder().AddRoundedRect(rrect).Finalize();
}

Path Path::MakeEllipse(const gfx::PointF& center,
                       float radius_x,
                       float radius_y) {
  return PathBuilder().AddEllipse(center, radius_x, radius_y).Finalize();
}

}  // namespace mitto
