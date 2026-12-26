// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2006, 2008, 2011 Apple Inc. All rights reserved.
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
// Where a hit test looks: a point, in the coordinates of the box that is
// tested, with the quad and bounds that it maps to through transforms. Only
// Blink's point-based tests are here, as scripts make no rect-based one, and
// so none of SVG's strokes and shapes.
//
// Upstream: third_party/blink/renderer/core/layout/hit_test_location.h
// Upstream: third_party/blink/renderer/core/layout/hit_test_location.cc

#ifndef MITTO_LAYOUT_HIT_TEST_LOCATION_H_
#define MITTO_LAYOUT_HIT_TEST_LOCATION_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class FloatRoundedRect;
class Path;

class HitTestLocation {
 public:
  // Note that all points are in contents (aka "page") coordinate space for the
  // document that is being hit tested.
  HitTestLocation();
  explicit HitTestLocation(const PhysicalOffset&);
  explicit HitTestLocation(const gfx::PointF&);
  // The bounding box isn't always a 1x1 rect even when the hit test is not
  // rect-based. When we hit test a transformed box and transform the hit test
  // location into the box's local coordinate space, the bounding box should
  // also be transformed accordingly.
  HitTestLocation(const gfx::PointF& point, const PhysicalRect& bounding_box);
  HitTestLocation(const HitTestLocation&, const PhysicalOffset& offset);
  HitTestLocation(const HitTestLocation&);
  HitTestLocation& operator=(const HitTestLocation&);

  const PhysicalOffset& Point() const { return point_; }
  gfx::Point RoundedPoint() const { return ToRoundedPoint(point_); }

  const PhysicalRect& BoundingBox() const { return bounding_box_; }

  // Returns the 1px x 1px hit test rect for a point.
  static PhysicalRect RectForPoint(const PhysicalOffset& point) {
    return PhysicalRect(point, PhysicalSize(LayoutUnit(1), LayoutUnit(1)));
  }

  bool Intersects(const PhysicalRect&) const;
  // Uses floating-point intersection, which uses inclusive intersection
  // (see PhysicalRect::InclusiveIntersect for a definition)
  bool Intersects(const gfx::RectF&) const;
  // As Blink's ContouredRect of round corners does.
  bool Intersects(const FloatRoundedRect&) const;
  bool Intersects(const gfx::QuadF&) const;
  bool Intersects(const Path&) const;
  bool ContainsPoint(const gfx::PointF&) const;

  const gfx::PointF& TransformedPoint() const { return transformed_point_; }
  const gfx::QuadF& TransformedRect() const { return transformed_rect_; }

 private:
  void Move(const PhysicalOffset& offset);

  // These are cached forms of the more accurate |transformed_point_| and
  // |transformed_rect_|, below.
  PhysicalOffset point_;
  PhysicalRect bounding_box_;

  gfx::PointF transformed_point_;
  gfx::QuadF transformed_rect_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_HIT_TEST_LOCATION_H_
