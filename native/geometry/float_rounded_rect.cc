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
// Upstream: third_party/blink/renderer/platform/geometry/float_rounded_rect.cc

#include "mitto/geometry/float_rounded_rect.h"

#include <algorithm>
#include <cmath>

#include "base/check_op.h"

namespace mitto {

void FloatRoundedRect::Radii::Scale(float factor) {
  if (factor == 1) {
    return;
  }
  for (gfx::SizeF* const corner :
       {&top_left, &top_right, &bottom_left, &bottom_right}) {
    corner->Scale(factor);
    // If either radius on a corner becomes zero, reset both radii on that
    // corner.
    if (!corner->width() || !corner->height()) {
      *corner = gfx::SizeF();
    }
  }
}

void FloatRoundedRect::Radii::Outset(const gfx::OutsetsF& outsets) {
  if (top_left.width() > 0) {
    top_left.set_width(top_left.width() + outsets.left());
  }
  if (top_left.height() > 0) {
    top_left.set_height(top_left.height() + outsets.top());
  }
  if (top_right.width() > 0) {
    top_right.set_width(top_right.width() + outsets.right());
  }
  if (top_right.height() > 0) {
    top_right.set_height(top_right.height() + outsets.top());
  }
  if (bottom_left.width() > 0) {
    bottom_left.set_width(bottom_left.width() + outsets.left());
  }
  if (bottom_left.height() > 0) {
    bottom_left.set_height(bottom_left.height() + outsets.bottom());
  }
  if (bottom_right.width() > 0) {
    bottom_right.set_width(bottom_right.width() + outsets.right());
  }
  if (bottom_right.height() > 0) {
    bottom_right.set_height(bottom_right.height() + outsets.bottom());
  }
}

namespace {

// From: https://drafts.csswg.org/css-backgrounds-3/#corner-shaping
// To compute the <dfn>adjusted radius dimension</dfn> given numbers |coverage|,
// |radius|, and |outset|:
float AdjustedRadiusDimension(float radius, float outset, float coverage) {
  //  1. If |radius| is greater than |spread|, or if |coverage| is greater
  // than 1, then return <code>|radius| + |outset|</code>.
  if (radius > outset || coverage > 1) {
    return radius + outset;
  }

  //  2. Let |ratio| be <code>|radius| / |outset|</code>.
  const float ratio = radius / outset;
  //  3. Return <code>|radius| + |outset| * (1 - (1 - |ratio|)<sup>3</sup> *
  //     (1- |coverage|<sup>3</sup>))</code>.
  return radius +
         outset * (1 - std::pow(1 - ratio, 3) * (1 - std::pow(coverage, 3)));
}

// From: https://drafts.csswg.org/css-backgrounds-3/#corner-shaping
// To compute the outset-adjusted border radius given the 2-dimensional
// |size|s |edge|, |radius|, and |outset|:
void ComputeOutsetAdjustedBorderRadius(gfx::SizeF& corner,
                                       const gfx::SizeF& edge,
                                       const gfx::Vector2dF& outset) {
  if (corner.IsZero() || outset.IsZero()) {
    return;
  }

  //  1. Let |coverage| be <code>2 * min(|radius|'s |width| / |edge|'s
  // |width|, |radius|'s |height| / |edge|'s |height|)</code>.
  const float coverage = 2 * std::min(corner.width() / edge.width(),
                                      corner.height() / edge.height());

  //  2. Let |adjustedRadiusWidth| be the |adjusted radius dimension| given
  // |coverage|, |radius|'s |width|, and |outset|'s |width|.
  corner.set_width(
      AdjustedRadiusDimension(corner.width(), outset.x(), coverage));
  //  3. Let |adjustedRadiusHeight| be the |adjusted radius dimension| given
  // |coverage|, |radius|'s |height|, and |outset|'s |height|.
  corner.set_height(
      AdjustedRadiusDimension(corner.height(), outset.y(), coverage));
}

}  // namespace

void FloatRoundedRect::Radii::OutsetWithCornerCorrection(
    const gfx::OutsetsF& outsets,
    const gfx::SizeF& box_size) {
  ComputeOutsetAdjustedBorderRadius(
      top_left, box_size, gfx::Vector2dF(outsets.left(), outsets.top()));
  ComputeOutsetAdjustedBorderRadius(
      top_right, box_size, gfx::Vector2dF(outsets.right(), outsets.top()));
  ComputeOutsetAdjustedBorderRadius(
      bottom_left, box_size, gfx::Vector2dF(outsets.left(), outsets.bottom()));
  ComputeOutsetAdjustedBorderRadius(
      bottom_right, box_size,
      gfx::Vector2dF(outsets.right(), outsets.bottom()));
}

void FloatRoundedRect::Outset(const gfx::OutsetsF& outsets) {
  rect_.Outset(outsets);
  radii_.Outset(outsets);
}

void FloatRoundedRect::OutsetWithCornerCorrection(
    const gfx::OutsetsF& outsets) {
  if (outsets.IsEmpty()) {
    return;
  }

  const gfx::SizeF size = rect_.size();
  rect_.Outset(outsets);
  if (!size.IsEmpty()) {
    radii_.OutsetWithCornerCorrection(outsets, size);
  }
}

void FloatRoundedRect::OutsetForShapeMargin(float outset) {
  DCHECK_GE(outset, 0);
  if (outset == 0) {
    return;
  }
  rect_.Outset(outset);
  const gfx::SizeF outset_size(outset, outset);
  radii_.top_left += outset_size;
  radii_.top_right += outset_size;
  radii_.bottom_left += outset_size;
  radii_.bottom_right += outset_size;
}

bool FloatRoundedRect::IntersectsQuad(const gfx::QuadF& quad) const {
  if (!quad.IntersectsRect(rect_)) {
    return false;
  }

  const auto [quad_min, quad_max] = quad.Extents();

  // For each corner, first check the remaining (two) separating axes of the
  // rectangle that encloses the corner. The other (two) axes coincide with the
  // axes of `rect_`. If none of those are separating, proceed to call
  // IntersectsRectPartial to check the potential axes of `quad`.

  if (!radii_.top_left.IsEmpty()) {
    const gfx::RectF corner_rect(TopLeftCorner());
    if (quad_min.y() <= corner_rect.bottom() &&
        quad_min.x() <= corner_rect.right() &&
        quad.IntersectsRectPartial(corner_rect)) {
      if (!quad.IntersectsEllipse(corner_rect.bottom_right(),
                                  corner_rect.size())) {
        return false;
      }
    }
  }

  if (!radii_.top_right.IsEmpty()) {
    const gfx::RectF corner_rect(TopRightCorner());
    if (quad_min.y() <= corner_rect.bottom() &&
        quad_max.x() >= corner_rect.x() &&
        quad.IntersectsRectPartial(corner_rect)) {
      if (!quad.IntersectsEllipse(corner_rect.bottom_left(),
                                  corner_rect.size())) {
        return false;
      }
    }
  }

  if (!radii_.bottom_left.IsEmpty()) {
    const gfx::RectF corner_rect(BottomLeftCorner());
    if (quad_max.y() >= corner_rect.y() &&
        quad_min.x() <= corner_rect.right() &&
        quad.IntersectsRectPartial(corner_rect)) {
      if (!quad.IntersectsEllipse(corner_rect.top_right(),
                                  corner_rect.size())) {
        return false;
      }
    }
  }

  if (!radii_.bottom_right.IsEmpty()) {
    const gfx::RectF corner_rect(BottomRightCorner());
    if (quad_max.y() >= corner_rect.y() && quad_max.x() >= corner_rect.x() &&
        quad.IntersectsRectPartial(corner_rect)) {
      if (!quad.IntersectsEllipse(corner_rect.origin(), corner_rect.size())) {
        return false;
      }
    }
  }

  return true;
}

void FloatRoundedRect::ConstrainRadii() {
  float factor = 1;

  const float horizontal_sum =
      std::max(radii_.top_left.width() + radii_.top_right.width(),
               radii_.bottom_left.width() + radii_.bottom_right.width());
  if (horizontal_sum > rect_.width()) {
    factor = std::min(rect_.width() / horizontal_sum, factor);
  }

  const float vertical_sum =
      std::max(radii_.top_left.height() + radii_.bottom_left.height(),
               radii_.top_right.height() + radii_.bottom_right.height());
  if (vertical_sum > rect_.height()) {
    factor = std::min(rect_.height() / vertical_sum, factor);
  }

  radii_.Scale(factor);
}

}  // namespace mitto
