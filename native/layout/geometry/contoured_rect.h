// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A rect whose corners have a radius and a curvature, as `corner-shape` gives
// them, which need not be round.
//
// Upstream: third_party/blink/renderer/platform/geometry/contoured_rect.h

#ifndef MITTO_LAYOUT_GEOMETRY_CONTOURED_RECT_H_
#define MITTO_LAYOUT_GEOMETRY_CONTOURED_RECT_H_

#include <optional>

#include "mitto/geometry/float_rounded_rect.h"
#include "ui/gfx/geometry/rect_f.h"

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

    constexpr bool operator==(const CornerCurvature&) const = default;

    float top_left = kRound;
    float top_right = kRound;
    float bottom_left = kRound;
    float bottom_right = kRound;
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
  const CornerCurvature& GetCornerCurvature() const {
    return corner_curvature_;
  }
  bool IsRounded() const { return rect_.IsRounded(); }
  bool IsEmpty() const { return rect_.IsEmpty(); }

  void OutsetForShapeMargin(float outset) {
    rect_.OutsetForShapeMargin(outset);
  }

  // None for a line above or below the rect.
  std::optional<Intercepts> XInterceptsAtY(float y) const;

 private:
  FloatRoundedRect rect_;
  CornerCurvature corner_curvature_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_CONTOURED_RECT_H_
