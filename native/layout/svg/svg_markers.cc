// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2005, 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Jeff Schiller <codedread@gmail.com>
// Copyright (C) 2011 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2011 University of Szeged
// Copyright (C) 2004, 2005, 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_path.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_resource_marker.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_shape.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_marker_data.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_marker_data.cc

#include "mitto/layout/svg/svg_markers.h"

#include <stddef.h>
#include <stdint.h>

#include <cmath>
#include <map>
#include <vector>

#include "base/auto_reset.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/numerics/angle_conversions.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/svg_path.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/svg_length.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_hidden_container.h"
#include "mitto/layout/svg/layout_svg_shape.h"
#include "mitto/layout/svg/svg_content_container.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/svg_resources.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/svg_path_normalizer.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathTypes.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkSpan.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

enum class MarkerType { kStart, kMid, kEnd };

struct MarkerPosition {
  MarkerType type;
  gfx::PointF origin;
  float angle;
};

double BisectingAngle(double in_angle, double out_angle) {
  const double diff = in_angle - out_angle;
  // WK193015: Prevent bugs due to angles being non-continuous.
  // Use an inclusive lower limit to not produce the same angle for both limits.
  if (diff > 180 || diff <= -180) {
    in_angle += 360;
  }
  return (in_angle + out_angle) / 2;
}

// SVGMarkerDataBuilder: where the markers of a path are, and their angles.
class MarkerDataBuilder final : public SvgPathConsumer {
  STACK_ALLOCATED();

 public:
  MarkerDataBuilder() = default;
  MarkerDataBuilder(const MarkerDataBuilder&) = delete;
  MarkerDataBuilder& operator=(const MarkerDataBuilder&) = delete;

  // Of an outline without curves, as every one is that is not a <path>'s.
  void Build(const SkPath& path);
  void Build(const SvgPath& path);

  const std::vector<MarkerPosition>& Positions() const { return positions_; }

  // SvgPathConsumer:
  void MoveTo(const gfx::PointF& point) override;
  void LineTo(const gfx::PointF& point) override;
  void CubicBezierTo(const gfx::PointF& control1,
                     const gfx::PointF& control2,
                     const gfx::PointF& end) override;
  void CloseSubpath() override;

 private:
  enum class ElementType { kMove, kLine, kCurve, kClose };
  enum class AngleType { kBisecting, kInbound, kOutbound };

  struct SegmentData {
    gfx::Vector2dF start_tangent;  // Tangent in the start point of the segment.
    gfx::Vector2dF end_tangent;    // Tangent in the end point of the segment.
    gfx::PointF position;          // The end point of the segment.
  };

  static void ComputeQuadTangents(SegmentData& data,
                                  const gfx::PointF& start,
                                  const gfx::PointF& control,
                                  const gfx::PointF& end);

  double CurrentAngle(AngleType type) const;
  AngleType DetermineAngleType(bool ends_subpath) const;
  void UpdateAngle(bool ends_subpath);
  // UpdateFromPathElement().
  void Update(ElementType type, const SegmentData& segment_data);
  void Flush();

  std::vector<MarkerPosition> positions_;
  size_t last_moveto_index_ = 0;
  ElementType last_element_type_ = ElementType::kMove;
  gfx::PointF origin_;
  gfx::PointF subpath_start_;
  gfx::Vector2dF in_slope_;
  gfx::Vector2dF out_slope_;
  gfx::Vector2dF last_moveto_out_slope_;
};

void MarkerDataBuilder::Build(const SkPath& path) {
  const SkSpan<const SkPoint> points = path.points();
  size_t index = 0;
  for (const SkPathVerb verb : path.verbs()) {
    switch (verb) {
      case SkPathVerb::kMove:
        MoveTo(gfx::PointF(points[index].x(), points[index].y()));
        ++index;
        break;
      case SkPathVerb::kLine:
        LineTo(gfx::PointF(points[index].x(), points[index].y()));
        ++index;
        break;
      case SkPathVerb::kClose:
        CloseSubpath();
        break;
      case SkPathVerb::kQuad:
      case SkPathVerb::kConic:
      case SkPathVerb::kCubic:
        NOTREACHED();
    }
  }
  Flush();
}

void MarkerDataBuilder::Build(const SvgPath& path) {
  SvgPathNormalizer normalizer(*this, SvgPathNormalizer::Arcs::kOneCurve);
  for (const SvgPathSegment& segment : path) {
    normalizer.EmitSegment(segment);
  }
  Flush();
}

void MarkerDataBuilder::MoveTo(const gfx::PointF& point) {
  Update(ElementType::kMove, {.start_tangent = point - origin_,
                              .end_tangent = point - origin_,
                              .position = point});
}

void MarkerDataBuilder::LineTo(const gfx::PointF& point) {
  Update(ElementType::kLine, {.start_tangent = point - origin_,
                              .end_tangent = point - origin_,
                              .position = point});
}

void MarkerDataBuilder::CubicBezierTo(const gfx::PointF& control1,
                                      const gfx::PointF& control2,
                                      const gfx::PointF& end) {
  SegmentData data = {.start_tangent = control1 - origin_,
                      .end_tangent = end - control2,
                      .position = end};
  if (data.start_tangent.IsZero()) {
    ComputeQuadTangents(data, control1, control2, end);
  } else if (data.end_tangent.IsZero()) {
    ComputeQuadTangents(data, origin_, control1, control2);
  }
  Update(ElementType::kCurve, data);
}

void MarkerDataBuilder::CloseSubpath() {
  gfx::Vector2dF tangent = subpath_start_ - origin_;
  // If the current point equals the start point of the subpath, and this
  // not a subpath with just a 'moveto', then use the saved tangent from
  // the start of the subpath.
  if (last_element_type_ != ElementType::kMove && tangent.IsZero()) {
    tangent = last_moveto_out_slope_;
  }
  Update(ElementType::kClose, {.start_tangent = tangent,
                               .end_tangent = tangent,
                               .position = subpath_start_});
}

// static
void MarkerDataBuilder::ComputeQuadTangents(SegmentData& data,
                                            const gfx::PointF& start,
                                            const gfx::PointF& control,
                                            const gfx::PointF& end) {
  data.start_tangent = control - start;
  data.end_tangent = end - control;
  if (data.start_tangent.IsZero()) {
    data.start_tangent = data.end_tangent;
  } else if (data.end_tangent.IsZero()) {
    data.end_tangent = data.start_tangent;
  }
}

double MarkerDataBuilder::CurrentAngle(AngleType type) const {
  // For details of this calculation, see:
  // http://www.w3.org/TR/SVG/single-page.html#painting-MarkerElement
  const double in_angle = base::RadToDeg(in_slope_.SlopeAngleRadians());
  const double out_angle = base::RadToDeg(out_slope_.SlopeAngleRadians());
  switch (type) {
    case AngleType::kOutbound:
      return out_angle;
    case AngleType::kBisecting:
      return BisectingAngle(in_angle, out_angle);
    case AngleType::kInbound:
      return in_angle;
  }
}

MarkerDataBuilder::AngleType MarkerDataBuilder::DetermineAngleType(
    bool ends_subpath) const {
  // If this is closing the path, (re)compute the angle to be the one bisecting
  // the in-slope of the 'close' and the out-slope of the 'move to'.
  if (last_element_type_ == ElementType::kClose) {
    return AngleType::kBisecting;
  }
  // If this is the end of an open subpath (closed subpaths handled above),
  // use the in-slope.
  if (ends_subpath) {
    return AngleType::kInbound;
  }
  // If `last_element_type_` is a 'move to', apply the same rule as for a
  // "start" marker. If needed we will backpatch the angle later.
  if (last_element_type_ == ElementType::kMove) {
    return AngleType::kOutbound;
  }
  // Else use the bisecting angle.
  return AngleType::kBisecting;
}

void MarkerDataBuilder::UpdateAngle(bool ends_subpath) {
  // When closing a subpath, update the current out-slope to be that of the
  // 'move to' command.
  if (last_element_type_ == ElementType::kClose) {
    out_slope_ = last_moveto_out_slope_;
  }
  const float angle =
      ClampToFloat(CurrentAngle(DetermineAngleType(ends_subpath)));
  // When closing a subpath, backpatch the first marker on that subpath.
  if (last_element_type_ == ElementType::kClose) {
    positions_[last_moveto_index_].angle = angle;
  }
  positions_.back().angle = angle;
}

void MarkerDataBuilder::Update(ElementType type,
                               const SegmentData& segment_data) {
  // First update the outgoing slope for the previous element.
  out_slope_ = segment_data.start_tangent;

  // Save the out-slope for the new subpath.
  if (last_element_type_ == ElementType::kMove) {
    last_moveto_out_slope_ = out_slope_;
  }

  // Record the angle for the previous element.
  const bool starts_new_subpath = type == ElementType::kMove;
  if (!positions_.empty()) {
    UpdateAngle(starts_new_subpath);
  }

  // Update the incoming slope for this marker position.
  in_slope_ = segment_data.end_tangent;

  // Update marker position.
  origin_ = segment_data.position;

  // If this is a 'move to' segment, save the point for use with 'close', and
  // the the index in the list to allow backpatching the angle on 'close'.
  if (starts_new_subpath) {
    subpath_start_ = segment_data.position;
    last_moveto_index_ = positions_.size();
  }

  last_element_type_ = type;

  // Output a marker for this element. The angle will be computed at a later
  // stage. Similarly for 'end' markers the marker type will be updated at a
  // later stage.
  const MarkerType marker_type =
      positions_.empty() ? MarkerType::kStart : MarkerType::kMid;
  positions_.push_back({marker_type, origin_, 0});
}

void MarkerDataBuilder::Flush() {
  if (positions_.empty()) {
    return;
  }
  UpdateAngle(/*ends_subpath=*/true);
  // Mark the last marker as 'end'.
  positions_.back().type = MarkerType::kEnd;
}

// LayoutSVGShape::StrokeWidthForMarkerUnits().
float StrokeWidthForMarkerUnits(const LayoutSVGShape& shape) {
  const float stroke_width = StrokeWidthFor(shape);
  if (!shape.HasNonScalingStroke()) {
    return stroke_width;
  }
  const AffineTransform transform = shape.ComputeNonScalingStrokeTransform();
  if (!transform.IsInvertible()) {
    return 0;
  }
  return stroke_width /
         ClampToFloat(std::sqrt(
             (transform.XScaleSquared() + transform.YScaleSquared()) / 2));
}

// The bounds of what each <marker> holds, in its own coordinates, which one
// query finds once. Two placements in each marker of a chain would else double
// the work with each. A circle of markers is broken for the whole query where
// its first reference has it broken, as Blink keeps that too.
using MarkerContentBounds =
    std::map<const LayoutSVGHiddenContainer*, gfx::RectF>;

gfx::RectF DecoratedBoundingBoxWith(const LayoutObject& object,
                                    MarkerContentBounds& marker_bounds);

// The union of the decorated bounding boxes in `container`, in its coordinates.
gfx::RectF DecoratedBoundingBoxOfChildren(const LayoutObject& container,
                                          MarkerContentBounds& marker_bounds) {
  gfx::RectF bounds;
  for (const LayoutObject* child = container.SlowFirstChild(); child;
       child = child->NextSibling()) {
    // Don't include elements that are not rendered.
    if (SVGContentContainer::HasValidBoundingBoxForContainer(*child)) {
      bounds.Union(child->LocalToSVGParentTransform().ToTransform().MapRect(
          DecoratedBoundingBoxWith(*child, marker_bounds)));
    }
  }
  return bounds;
}

gfx::RectF ContentBoundsOf(const LayoutSVGHiddenContainer& marker,
                           MarkerContentBounds& marker_bounds) {
  if (const auto found = marker_bounds.find(&marker);
      found != marker_bounds.end()) {
    return found->second;
  }
  const base::AutoReset<bool> use = marker.Use();
  const gfx::RectF bounds =
      DecoratedBoundingBoxOfChildren(marker, marker_bounds);
  marker_bounds.emplace(&marker, bounds);
  return bounds;
}

// LayoutSVGResourceMarker::MarkerBoundaries() at `position`, with
// MarkerTransformation().
gfx::RectF MarkerBoundaries(const LayoutSVGHiddenContainer& marker,
                            const MarkerPosition& position,
                            float stroke_width,
                            MarkerContentBounds& marker_bounds) {
  auto& element = static_cast<SVGMarkerElement&>(*marker.GetElement());
  // UpdateLocalTransform().
  const AffineTransform local_to_parent_transform =
      element.ViewBoxToViewTransform(
          gfx::SizeF(element.MarkerWidth()->UserUnits(),
                     element.MarkerHeight()->UserUnits()));

  // Apply scaling according to markerUnits ('strokeWidth' or 'userSpaceOnUse'.)
  constexpr uint16_t kStrokeWidth = 2;
  const float marker_scale =
      element.MarkerUnits()->BaseVal() == kStrokeWidth ? stroke_width : 1;

  double computed_angle = position.angle;
  const SVGAngleValue& orient = element.OrientAngle()->BaseValue();
  if (orient.orient == SVGAngleValue::kAngle) {
    computed_angle = orient.Value();
  } else if (position.type == MarkerType::kStart &&
             orient.orient == SVGAngleValue::kAutoStartReverse) {
    computed_angle += 180;
  }

  AffineTransform transform;
  transform.Translate(position.origin.x(), position.origin.y());
  transform.Rotate(computed_angle);
  transform.Scale(marker_scale);

  // The reference point (refX, refY) is in the coordinate space of the marker's
  // contents so we include the value in each marker's transform.
  const gfx::PointF mapped_reference_point = local_to_parent_transform.MapPoint(
      gfx::PointF(element.RefX()->UserUnits(), element.RefY()->UserUnits()));
  transform.Translate(-mapped_reference_point.x(), -mapped_reference_point.y());

  return transform.MapRect(local_to_parent_transform.MapRect(
      ContentBoundsOf(marker, marker_bounds)));
}

// The bounds that LayoutSVGPath::UpdateMarkerBounds() adds to those of the
// stroke, with UpdateMarkerPositions().
gfx::RectF MarkerBounds(const LayoutSVGShape& shape,
                        MarkerContentBounds& marker_bounds) {
  SVGElement* const element = shape.GetElement();
  const bool is_path = IsSVGElementNamed(element, u"path");
  if (!is_path && !IsSVGElementNamed(element, u"line") &&
      !IsSVGElementNamed(element, u"polygon") &&
      !IsSVGElementNamed(element, u"polyline")) {
    return gfx::RectF();
  }

  const ComputedStyle& style = shape.Style();
  const LayoutSVGHiddenContainer* const marker_start =
      svg_resources::MarkerFor(shape, style.MarkerStartResource());
  const LayoutSVGHiddenContainer* const marker_mid =
      svg_resources::MarkerFor(shape, style.MarkerMidResource());
  const LayoutSVGHiddenContainer* const marker_end =
      svg_resources::MarkerFor(shape, style.MarkerEndResource());
  if (!marker_start && !marker_mid && !marker_end) {
    return gfx::RectF();
  }

  auto& geometry_element = static_cast<SVGGeometryElement&>(*element);
  MarkerDataBuilder builder;
  if (is_path) {
    builder.Build(static_cast<SVGPathElement&>(geometry_element).PathData());
  } else {
    builder.Build(geometry_element.AsPath().GetSkPath());
  }

  const float stroke_width = StrokeWidthForMarkerUnits(shape);
  gfx::RectF boundaries;
  for (const MarkerPosition& position : builder.Positions()) {
    const LayoutSVGHiddenContainer* marker = nullptr;
    switch (position.type) {
      case MarkerType::kStart:
        marker = marker_start;
        break;
      case MarkerType::kMid:
        marker = marker_mid;
        break;
      case MarkerType::kEnd:
        marker = marker_end;
        break;
    }
    if (marker) {
      boundaries.Union(
          MarkerBoundaries(*marker, position, stroke_width, marker_bounds));
    }
  }
  return boundaries;
}

gfx::RectF DecoratedBoundingBoxWith(const LayoutObject& object,
                                    MarkerContentBounds& marker_bounds) {
  if (const auto* const shape = DynamicTo<LayoutSVGShape>(object)) {
    gfx::RectF bounds = shape->DecoratedBoundingBox();
    if (!shape->IsShapeEmpty()) {
      bounds.Union(MarkerBounds(*shape, marker_bounds));
    }
    return bounds;
  }
  return object.IsSVGContainer()
             ? DecoratedBoundingBoxOfChildren(object, marker_bounds)
             : object.DecoratedBoundingBox();
}

}  // namespace

gfx::RectF DecoratedBoundingBoxWithMarkers(const LayoutObject& object) {
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  MarkerContentBounds marker_bounds;
  return DecoratedBoundingBoxWith(object, marker_bounds);
}

}  // namespace mitto
