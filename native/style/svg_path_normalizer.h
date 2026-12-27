// Copyright (C) 2002, 2003 The Karbon Developers
// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// The segments of an SVG path as moves, lines and cubic curves with absolute
// points, in Blink's own arithmetic.
//
// Upstream: third_party/blink/renderer/core/svg/svg_path_consumer.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_parser.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_parser.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_marker_data.cc

#ifndef MITTO_STYLE_SVG_PATH_NORMALIZER_H_
#define MITTO_STYLE_SVG_PATH_NORMALIZER_H_

#include <vector>

#include "base/memory/stack_allocated.h"
#include "mitto/css/svg_path.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

// What a normalizer gives the segments to.
class SvgPathConsumer {
 public:
  virtual void MoveTo(const gfx::PointF& point) = 0;
  virtual void LineTo(const gfx::PointF& point) = 0;
  virtual void CubicBezierTo(const gfx::PointF& control1,
                             const gfx::PointF& control2,
                             const gfx::PointF& end) = 0;
  virtual void CloseSubpath() = 0;

 protected:
  ~SvgPathConsumer() = default;
};

// SVGPathNormalizer.
class SvgPathNormalizer {
  STACK_ALLOCATED();

 public:
  // An arc is as many curves as come close to it, or the one that starts and
  // ends as it does, as Blink's MarkerPathSegmentProcessor has it.
  enum class Arcs { kCurves, kOneCurve };

  explicit SvgPathNormalizer(SvgPathConsumer& consumer,
                             Arcs arcs = Arcs::kCurves);
  SvgPathNormalizer(const SvgPathNormalizer&) = delete;
  SvgPathNormalizer& operator=(const SvgPathNormalizer&) = delete;

  void EmitSegment(const SvgPathSegment& segment);

 private:
  struct Curve {
    gfx::PointF control1;
    gfx::PointF control2;
    gfx::PointF end;
  };

  void EmitArc(const SvgPathSegment& segment, const gfx::PointF& target_point);
  bool DecomposeArcToCubic(const SvgPathSegment& segment,
                           const gfx::PointF& target_point,
                           std::vector<Curve>& curves) const;

  SvgPathConsumer& consumer_;
  const Arcs arcs_;
  gfx::PointF control_point_;
  gfx::PointF current_point_;
  gfx::PointF sub_path_point_;
  SvgPathCommand last_command_ = SvgPathCommand::kUnknown;
};

}  // namespace mitto

#endif  // MITTO_STYLE_SVG_PATH_NORMALIZER_H_
