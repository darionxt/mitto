// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A rect whose corners have a radius and a curvature, as `corner-shape` gives
// them, which need not be round.
//
// Upstream: third_party/blink/renderer/platform/geometry/contoured_rect.h

#ifndef MITTO_GEOMETRY_CONTOURED_RECT_H_
#define MITTO_GEOMETRY_CONTOURED_RECT_H_

#include <stddef.h>

#include <algorithm>
#include <array>
#include <optional>

#include "mitto/geometry/float_rounded_rect.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

class ContouredRect {
 public:
  // A corner curvature is the exponent of a superellipse quadrant.
  // e.g. 2 is round, 1 is bevel/angled, infinity is defunct/straight.
  // This is equivalent to 2^s, where s is the superellipse parameter.
  // See https://drafts.csswg.org/css-borders-4/#superellipse-parameter
  struct CornerCurvature {
    static constexpr float kRound = 2;
    static constexpr float kBevel = 1;
    static constexpr float kStraight = 1000;
    static constexpr float kNotch = 1 / kStraight;

    constexpr bool operator==(const CornerCurvature&) const = default;

    constexpr bool IsRound() const { return *this == CornerCurvature(); }
    constexpr bool IsConvex() const {
      return top_left >= kBevel && top_right >= kBevel &&
             bottom_left >= kBevel && bottom_right >= kBevel;
    }

    float top_left = kRound;
    float top_right = kRound;
    float bottom_left = kRound;
    float bottom_right = kRound;
  };

  // A Corner is a axis-aligned quad, with the points ordered (start, outer,
  // end, center), and a curvature. It is used as a convenient way to perform
  // corner-related computations without having to worry about the
  // transpositions of the different corners.
  class Corner {
   public:
    // `rotation` is 0 for a top right corner, and one more for each next one
    // clockwise.
    Corner(const gfx::RectF& rect, size_t rotation, float curvature);
    Corner(const std::array<gfx::PointF, 4>& vertices, float curvature)
        : vertices_(vertices), curvature_(ClampCurvature(curvature)) {}

    const gfx::PointF& Start() const { return vertices_[0]; }
    const gfx::PointF& Outer() const { return vertices_[1]; }
    const gfx::PointF& End() const { return vertices_[2]; }
    const gfx::PointF& Center() const { return vertices_[3]; }
    float Curvature() const { return curvature_; }

    bool IsStraight() const { return curvature_ == CornerCurvature::kStraight; }
    bool IsBevel() const { return curvature_ == CornerCurvature::kBevel; }
    bool IsRound() const { return curvature_ == CornerCurvature::kRound; }
    bool IsNotch() const { return curvature_ == CornerCurvature::kNotch; }
    bool IsConcave() const { return curvature_ < 1; }
    bool IsEmpty() const { return v1().Length() == 0 || v2().Length() == 0; }
    bool operator==(const Corner&) const = default;

    // Invert the curvature
    Corner Inverse() const {
      return Corner({Start(), Center(), End(), Outer()}, 1 / Curvature());
    }

    gfx::RectF BoundingBox() const { return gfx::BoundingRect(Start(), End()); }

    gfx::Vector2dF v1() const { return Outer() - Start(); }
    gfx::Vector2dF v2() const { return End() - Outer(); }
    gfx::Vector2dF v3() const { return Center() - End(); }
    gfx::Vector2dF v4() const { return Start() - Center(); }

    // The middle of the curve.
    gfx::PointF HalfCorner() const {
      const float half_corner = HalfCornerForCurvature(curvature_);
      return MapPoint(gfx::Vector2dF(half_corner, half_corner));
    }
    static float HalfCornerForCurvature(float curvature);

    // Of a point where the center is 0,0 and the outer corner is 1,1.
    gfx::PointF MapPoint(const gfx::Vector2dF& normalized_point) const {
      return Center() + gfx::ScaleVector2d(v1(), normalized_point.x()) +
             gfx::ScaleVector2d(v4(), normalized_point.y());
    }

    // This corner of the inside or the outside of a border whose other edge has
    // `origin`, moved and curved so that the border is as thick all along the
    // curve. `edge_inset_start` and `edge_inset_end` are how far the sides that
    // the corner starts and ends at are inside of the origin's.
    Corner AlignedToOrigin(const Corner& origin,
                           float edge_inset_start,
                           float edge_inset_end) const;

   private:
    static float ClampCurvature(float curvature) {
      return std::clamp(curvature, CornerCurvature::kNotch,
                        CornerCurvature::kStraight);
    }

    std::array<gfx::PointF, 4> vertices_;
    float curvature_;
  };

  // What a horizontal line has of the rect.
  struct Intercepts {
    float min_x;
    float max_x;
  };

  explicit ContouredRect(const FloatRoundedRect& rect) : rect_(rect) {}
  ContouredRect(const FloatRoundedRect& rect, const CornerCurvature& curvature)
      : rect_(rect), corner_curvature_(curvature) {}

  bool operator==(const ContouredRect&) const = default;

  const gfx::RectF& Rect() const { return rect_.Rect(); }
  const FloatRoundedRect& AsRoundedRect() const { return rect_; }
  const FloatRoundedRect::Radii& GetRadii() const { return rect_.GetRadii(); }
  const CornerCurvature& GetCornerCurvature() const {
    return corner_curvature_;
  }
  bool IsRounded() const {
    return rect_.IsRounded() || (origin_rect_ && origin_rect_->IsRounded());
  }
  bool IsEmpty() const { return rect_.IsEmpty(); }
  bool HasRoundCurvature() const {
    return corner_curvature_.IsRound() || !IsRounded();
  }

  void SetRadii(const FloatRoundedRect::Radii& radii) { rect_.SetRadii(radii); }
  void SetCornerCurvature(const CornerCurvature& curvature) {
    corner_curvature_ = curvature;
  }

  void Outset(const gfx::OutsetsF& outsets) { rect_.Outset(outsets); }
  void OutsetWithCornerCorrection(const gfx::OutsetsF& outsets) {
    rect_.OutsetWithCornerCorrection(outsets);
  }
  void OutsetForShapeMargin(float outset) {
    rect_.OutsetForShapeMargin(outset);
  }

  // The origin rect, which usually correspond to the border box of an element,
  // is used to align the curves of an inset/outset ContouredRect to the
  // original ContouredRect, so that the curve thickness appears to be constant.
  const FloatRoundedRect& GetOriginRect() const {
    return origin_rect_ ? *origin_rect_ : rect_;
  }
  void SetOriginRect(const FloatRoundedRect& rect) { origin_rect_ = rect; }

  // The corners of a rect that is its own origin. Those of another one are cut
  // out of it by curves that can start or end outside of the corner.
  Corner TopRightCorner() const {
    return Corner(rect_.TopRightCorner(), 0, corner_curvature_.top_right);
  }
  Corner BottomRightCorner() const {
    return Corner(rect_.BottomRightCorner(), 1, corner_curvature_.bottom_right);
  }
  Corner BottomLeftCorner() const {
    return Corner(rect_.BottomLeftCorner(), 2, corner_curvature_.bottom_left);
  }
  Corner TopLeftCorner() const {
    return Corner(rect_.TopLeftCorner(), 3, corner_curvature_.top_left);
  }

  // Whether the convex quad and the rect inside its curves have a part in
  // common. For corners that are not round, see Path::Intersects().
  bool IntersectsQuad(const gfx::QuadF& quad) const;

  // None for a line above or below the rect.
  std::optional<Intercepts> XInterceptsAtY(float y) const;

 private:
  FloatRoundedRect rect_;
  CornerCurvature corner_curvature_;
  std::optional<FloatRoundedRect> origin_rect_;
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_CONTOURED_RECT_H_
