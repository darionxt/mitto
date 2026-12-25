// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
// A rect with rounded corners, where each corner has a radius of its own along
// each axis.
//
// The radii may be larger than the rect until ConstrainRadii().
//
// Upstream: third_party/blink/renderer/platform/geometry/float_rounded_rect.h

#ifndef MITTO_GEOMETRY_FLOAT_ROUNDED_RECT_H_
#define MITTO_GEOMETRY_FLOAT_ROUNDED_RECT_H_

#include <array>

#include "third_party/skia/include/core/SkRRect.h"
#include "ui/gfx/geometry/insets_f.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

class FloatRoundedRect {
 public:
  struct Radii {
    constexpr bool operator==(const Radii&) const = default;

    constexpr bool IsZero() const {
      return top_left.IsZero() && top_right.IsZero() && bottom_left.IsZero() &&
             bottom_right.IsZero();
    }

    void Scale(float factor);
    // Moves each edge of the corners that are rounded by `outsets`.
    void Outset(const gfx::OutsetsF& outsets);
    // Outsets the corners as
    // https://drafts.csswg.org/css-backgrounds-3/#corner-shaping says, for a
    // box of `box_size`.
    void OutsetWithCornerCorrection(const gfx::OutsetsF& outsets,
                                    const gfx::SizeF& box_size);

    gfx::SizeF top_left;
    gfx::SizeF top_right;
    gfx::SizeF bottom_left;
    gfx::SizeF bottom_right;
  };

  constexpr FloatRoundedRect() = default;
  explicit FloatRoundedRect(const gfx::RectF& rect, const Radii& radii = {})
      : rect_(rect), radii_(radii) {}

  constexpr bool operator==(const FloatRoundedRect&) const = default;

  constexpr const gfx::RectF& Rect() const { return rect_; }
  constexpr const Radii& GetRadii() const { return radii_; }
  constexpr bool IsRounded() const { return !radii_.IsZero(); }
  constexpr bool IsEmpty() const { return rect_.IsEmpty(); }

  void SetRadii(const Radii& radii) { radii_ = radii; }

  void Move(const gfx::Vector2dF& offset) { rect_.Offset(offset); }
  void Outset(const gfx::OutsetsF& outsets);
  void Inset(const gfx::InsetsF& insets) { Outset(insets.ToOutsets()); }
  // Outsets the rect, and its corners as
  // https://drafts.csswg.org/css-backgrounds-3/#corner-shaping says.
  void OutsetWithCornerCorrection(const gfx::OutsetsF& outsets);

  gfx::RectF TopLeftCorner() const {
    return gfx::RectF(rect_.origin(), radii_.top_left);
  }
  gfx::RectF TopRightCorner() const {
    return gfx::RectF(rect_.right() - radii_.top_right.width(), rect_.y(),
                      radii_.top_right.width(), radii_.top_right.height());
  }
  gfx::RectF BottomLeftCorner() const {
    return gfx::RectF(rect_.x(), rect_.bottom() - radii_.bottom_left.height(),
                      radii_.bottom_left.width(), radii_.bottom_left.height());
  }
  gfx::RectF BottomRightCorner() const {
    return gfx::RectF(rect_.right() - radii_.bottom_right.width(),
                      rect_.bottom() - radii_.bottom_right.height(),
                      radii_.bottom_right.width(),
                      radii_.bottom_right.height());
  }

  // Inflates the rounded rect by the specified amount on each side and corner
  // for shape-margin. `outset` must be non-negative. This always expands by
  // radial distance, and so rounds a sharp corner too. See
  // https://drafts.csswg.org/css-shapes/#shape-margin-property.
  void OutsetForShapeMargin(float outset);

  // Tests whether the quad intersects any part of this rounded rectangle.
  // This only works for convex quads.
  bool IntersectsQuad(const gfx::QuadF&) const;

  // Constrains the radii to be no bigger than the size of Rect().
  void ConstrainRadii();

  explicit operator SkRRect() const;

 private:
  gfx::RectF rect_;
  Radii radii_;
};

inline FloatRoundedRect::operator SkRRect() const {
  SkRRect rrect;

  if (IsRounded()) {
    std::array<SkVector, 4> radii;
    radii[SkRRect::kUpperLeft_Corner].set(TopLeftCorner().width(),
                                          TopLeftCorner().height());
    radii[SkRRect::kUpperRight_Corner].set(TopRightCorner().width(),
                                           TopRightCorner().height());
    radii[SkRRect::kLowerRight_Corner].set(BottomRightCorner().width(),
                                           BottomRightCorner().height());
    radii[SkRRect::kLowerLeft_Corner].set(BottomLeftCorner().width(),
                                          BottomLeftCorner().height());

    rrect.setRectRadii(gfx::RectFToSkRect(Rect()), radii.data());
  } else {
    rrect.setRect(gfx::RectFToSkRect(Rect()));
  }

  return rrect;
}

}  // namespace mitto

#endif  // MITTO_GEOMETRY_FLOAT_ROUNDED_RECT_H_
