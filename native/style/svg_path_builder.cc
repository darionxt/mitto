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
// Upstream: third_party/blink/renderer/core/svg/svg_path_builder.cc

#include "mitto/style/svg_path_builder.h"

#include "base/notreached.h"
#include "third_party/skia/include/core/SkPathTypes.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

gfx::PointF PointOf(const SvgPathPoint& point) {
  return gfx::PointF(point.x, point.y);
}

gfx::Vector2dF OffsetOf(const SvgPathPoint& point) {
  return gfx::Vector2dF(point.x, point.y);
}

}  // namespace

SkPathFillType FillTypeOf(WindRule rule) {
  return rule == WindRule::kEvenOdd ? SkPathFillType::kEvenOdd
                                    : SkPathFillType::kWinding;
}

void SetWindRule(PathBuilder& builder, WindRule rule) {
  builder.SetFillType(FillTypeOf(rule));
}

SvgPathBuilder::SvgPathBuilder(WindRule rule) {
  SetWindRule(path_builder_, rule);
}

gfx::PointF SvgPathBuilder::SmoothControl(bool is_compatible_segment) const {
  // The control point is assumed to be the reflection of the control point on
  // the previous command relative to the current point. If there is no previous
  // command or if the previous command was not a [quad/cubic], assume the
  // control point is coincident with the current point.
  // [https://www.w3.org/TR/SVG/paths.html#PathDataCubicBezierCommands]
  // [https://www.w3.org/TR/SVG/paths.html#PathDataQuadraticBezierCommands]
  gfx::PointF control_point = current_point_;
  if (is_compatible_segment) {
    control_point += current_point_ - last_control_point_;
  }

  return control_point;
}

void SvgPathBuilder::EmitClose() {
  path_builder_.Close();

  // At the end of the [closepath] command, the new current
  // point is set to the initial point of the current subpath.
  // [https://www.w3.org/TR/SVG/paths.html#PathDataClosePathCommand]
  current_point_ = subpath_point_;
}

void SvgPathBuilder::EmitMoveTo(const gfx::PointF& p) {
  path_builder_.MoveTo(p);

  subpath_point_ = p;
  current_point_ = p;
}

void SvgPathBuilder::EmitLineTo(const gfx::PointF& p) {
  path_builder_.LineTo(p);
  current_point_ = p;
}

void SvgPathBuilder::EmitQuadTo(const gfx::PointF& c0, const gfx::PointF& p) {
  path_builder_.QuadTo(c0, p);
  last_control_point_ = c0;
  current_point_ = p;
}

void SvgPathBuilder::EmitSmoothQuadTo(const gfx::PointF& p) {
  bool last_was_quadratic =
      last_command_ == SvgPathCommand::kCurveToQuadraticAbs ||
      last_command_ == SvgPathCommand::kCurveToQuadraticRel ||
      last_command_ == SvgPathCommand::kCurveToQuadraticSmoothAbs ||
      last_command_ == SvgPathCommand::kCurveToQuadraticSmoothRel;

  EmitQuadTo(SmoothControl(last_was_quadratic), p);
}

void SvgPathBuilder::EmitCubicTo(const gfx::PointF& c0,
                                 const gfx::PointF& c1,
                                 const gfx::PointF& p) {
  path_builder_.CubicTo(c0, c1, p);
  last_control_point_ = c1;
  current_point_ = p;
}

void SvgPathBuilder::EmitSmoothCubicTo(const gfx::PointF& c1,
                                       const gfx::PointF& p) {
  bool last_was_cubic =
      last_command_ == SvgPathCommand::kCurveToCubicAbs ||
      last_command_ == SvgPathCommand::kCurveToCubicRel ||
      last_command_ == SvgPathCommand::kCurveToCubicSmoothAbs ||
      last_command_ == SvgPathCommand::kCurveToCubicSmoothRel;

  EmitCubicTo(SmoothControl(last_was_cubic), c1, p);
}

void SvgPathBuilder::EmitArcTo(const gfx::PointF& p,
                               const SvgPathSegment& segment) {
  path_builder_.ArcTo(p, segment.point1.x, segment.point1.y, segment.point2.x,
                      segment.arc_large, segment.arc_sweep);
  current_point_ = p;
}

void SvgPathBuilder::EmitSegment(const SvgPathSegment& segment) {
  switch (segment.command) {
    case SvgPathCommand::kClosePath:
      EmitClose();
      break;
    case SvgPathCommand::kMoveToAbs:
      EmitMoveTo(PointOf(segment.target));
      break;
    case SvgPathCommand::kMoveToRel:
      EmitMoveTo(current_point_ + OffsetOf(segment.target));
      break;
    case SvgPathCommand::kLineToAbs:
      EmitLineTo(PointOf(segment.target));
      break;
    case SvgPathCommand::kLineToRel:
      EmitLineTo(current_point_ + OffsetOf(segment.target));
      break;
    case SvgPathCommand::kLineToHorizontalAbs:
      EmitLineTo(gfx::PointF(segment.target.x, current_point_.y()));
      break;
    case SvgPathCommand::kLineToHorizontalRel:
      EmitLineTo(current_point_ + gfx::Vector2dF(segment.target.x, 0));
      break;
    case SvgPathCommand::kLineToVerticalAbs:
      EmitLineTo(gfx::PointF(current_point_.x(), segment.target.y));
      break;
    case SvgPathCommand::kLineToVerticalRel:
      EmitLineTo(current_point_ + gfx::Vector2dF(0, segment.target.y));
      break;
    case SvgPathCommand::kCurveToQuadraticAbs:
      EmitQuadTo(PointOf(segment.point1), PointOf(segment.target));
      break;
    case SvgPathCommand::kCurveToQuadraticRel:
      EmitQuadTo(current_point_ + OffsetOf(segment.point1),
                 current_point_ + OffsetOf(segment.target));
      break;
    case SvgPathCommand::kCurveToQuadraticSmoothAbs:
      EmitSmoothQuadTo(PointOf(segment.target));
      break;
    case SvgPathCommand::kCurveToQuadraticSmoothRel:
      EmitSmoothQuadTo(current_point_ + OffsetOf(segment.target));
      break;
    case SvgPathCommand::kCurveToCubicAbs:
      EmitCubicTo(PointOf(segment.point1), PointOf(segment.point2),
                  PointOf(segment.target));
      break;
    case SvgPathCommand::kCurveToCubicRel:
      EmitCubicTo(current_point_ + OffsetOf(segment.point1),
                  current_point_ + OffsetOf(segment.point2),
                  current_point_ + OffsetOf(segment.target));
      break;
    case SvgPathCommand::kCurveToCubicSmoothAbs:
      EmitSmoothCubicTo(PointOf(segment.point2), PointOf(segment.target));
      break;
    case SvgPathCommand::kCurveToCubicSmoothRel:
      EmitSmoothCubicTo(current_point_ + OffsetOf(segment.point2),
                        current_point_ + OffsetOf(segment.target));
      break;
    case SvgPathCommand::kArcAbs:
      EmitArcTo(PointOf(segment.target), segment);
      break;
    case SvgPathCommand::kArcRel:
      EmitArcTo(current_point_ + OffsetOf(segment.target), segment);
      break;
    case SvgPathCommand::kUnknown:
      NOTREACHED();
  }

  last_command_ = segment.command;
}

}  // namespace mitto
