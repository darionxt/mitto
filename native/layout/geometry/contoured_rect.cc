// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/geometry/contoured_rect.cc

#include "mitto/layout/geometry/contoured_rect.h"

#include <cmath>

#include "base/check_op.h"

namespace mitto {

namespace {

using CornerCurvature = ContouredRect::CornerCurvature;

float CornerRectIntercept(float y,
                          const gfx::RectF& corner_rect,
                          float curvature) {
  DCHECK_GT(corner_rect.height(), 0);

  // Retain existing logic for rounded curvature, to keep backwards
  // compatibility. The general-case version has some floating point rounding
  // differences.
  if (curvature == CornerCurvature::kRound) {
    return corner_rect.width() *
           sqrt(1 - (y * y) / (corner_rect.height() * corner_rect.height()));
  }

  // A concave superellipse is a mirror image of the convex version, rather than
  // the direct superellipse.
  if (curvature < CornerCurvature::kBevel) {
    return corner_rect.width() - CornerRectIntercept(corner_rect.height() - y,
                                                     corner_rect,
                                                     1 / curvature);
  }
  return corner_rect.width() *
         std::pow(1 - std::pow(y / corner_rect.height(), curvature),
                  1 / curvature);
}

}  // namespace

std::optional<ContouredRect::Intercepts> ContouredRect::XInterceptsAtY(
    float y) const {
  if (y < Rect().y() || y > Rect().bottom()) {
    return std::nullopt;
  }

  Intercepts intercepts = {.min_x = Rect().x(), .max_x = Rect().right()};
  if (!IsRounded()) {
    return intercepts;
  }

  const gfx::RectF top_left_rect = rect_.TopLeftCorner();
  const gfx::RectF bottom_left_rect = rect_.BottomLeftCorner();
  if (!top_left_rect.IsEmpty() && y >= top_left_rect.y() &&
      y < top_left_rect.bottom()) {
    intercepts.min_x =
        top_left_rect.right() - CornerRectIntercept(top_left_rect.bottom() - y,
                                                    top_left_rect,
                                                    corner_curvature_.top_left);
  } else if (!bottom_left_rect.IsEmpty() && y >= bottom_left_rect.y() &&
             y <= bottom_left_rect.bottom()) {
    intercepts.min_x =
        bottom_left_rect.right() -
        CornerRectIntercept(y - bottom_left_rect.y(), bottom_left_rect,
                            corner_curvature_.bottom_left);
  }

  const gfx::RectF top_right_rect = rect_.TopRightCorner();
  const gfx::RectF bottom_right_rect = rect_.BottomRightCorner();
  if (!top_right_rect.IsEmpty() && y >= top_right_rect.y() &&
      y <= top_right_rect.bottom()) {
    intercepts.max_x =
        top_right_rect.x() + CornerRectIntercept(top_right_rect.bottom() - y,
                                                 top_right_rect,
                                                 corner_curvature_.top_right);
  } else if (!bottom_right_rect.IsEmpty() && y >= bottom_right_rect.y() &&
             y <= bottom_right_rect.bottom()) {
    intercepts.max_x =
        bottom_right_rect.x() +
        CornerRectIntercept(y - bottom_right_rect.y(), bottom_right_rect,
                            corner_curvature_.bottom_right);
  }

  return intercepts;
}

}  // namespace mitto
