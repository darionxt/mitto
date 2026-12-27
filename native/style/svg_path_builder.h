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
// The outline that the commands of an SVG path draw, which CSS's path() and
// shape() are made of.
//
// Upstream: third_party/blink/renderer/core/svg/svg_path_builder.h
// Upstream: third_party/blink/renderer/core/svg/svg_path_builder.cc

#ifndef MITTO_STYLE_SVG_PATH_BUILDER_H_
#define MITTO_STYLE_SVG_PATH_BUILDER_H_

#include "mitto/css/svg_path.h"
#include "mitto/css/wind_rule.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/path_builder.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

// WebCoreWindRuleToSkFillType().
SkPathFillType FillTypeOf(WindRule rule);

// PathBuilder's SetWindRule().
void SetWindRule(PathBuilder& builder, WindRule rule);

class SvgPathBuilder final {
 public:
  explicit SvgPathBuilder(WindRule rule);
  SvgPathBuilder(const SvgPathBuilder&) = delete;
  SvgPathBuilder& operator=(const SvgPathBuilder&) = delete;

  void EmitSegment(const SvgPathSegment& segment);

  const gfx::PointF& CurrentPoint() const { return current_point_; }

  Path Finalize() { return path_builder_.Finalize(); }

  void Transform(const SkMatrix& transform) {
    path_builder_.Transform(transform);
  }

 private:
  void EmitClose();
  void EmitMoveTo(const gfx::PointF& p);
  void EmitLineTo(const gfx::PointF& p);
  void EmitQuadTo(const gfx::PointF& c0, const gfx::PointF& p);
  void EmitSmoothQuadTo(const gfx::PointF& p);
  void EmitCubicTo(const gfx::PointF& c0,
                   const gfx::PointF& c1,
                   const gfx::PointF& p);
  void EmitSmoothCubicTo(const gfx::PointF& c1, const gfx::PointF& p);
  void EmitArcTo(const gfx::PointF& p, const SvgPathSegment& segment);

  gfx::PointF SmoothControl(bool is_smooth) const;

  PathBuilder path_builder_;

  SvgPathCommand last_command_ = SvgPathCommand::kUnknown;
  gfx::PointF subpath_point_;
  gfx::PointF current_point_;
  gfx::PointF last_control_point_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_SVG_PATH_BUILDER_H_
