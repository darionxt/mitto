// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2005, 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Jeff Schiller <codedread@gmail.com>
// Copyright (C) 2011 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2011 University of Szeged
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) 2005 Eric Seidel <eric@webkit.org>
// Copyright (C) 2006 Apple Computer, Inc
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

#include "mitto/layout/svg/layout_svg_shape.h"

#include <algorithm>
#include <memory>
#include <numbers>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/values_equivalent.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_list.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/stroke_data.h"
#include "mitto/layout/box_fragment_painter.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_phase.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/pointer_events_hit_rules.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/svg_markers.h"
#include "mitto/layout/svg/svg_resources.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/rect_conversions.h"

namespace mitto {

namespace {

using GeometryType = LayoutSVGShape::GeometryType;

void ClampBoundsToFinite(gfx::RectF& bounds) {
  bounds.set_x(ClampToFloat(bounds.x()));
  bounds.set_y(ClampToFloat(bounds.y()));
  bounds.set_width(ClampToFloat(bounds.width()));
  bounds.set_height(ClampToFloat(bounds.height()));
}

bool HasPercentage(const CssValue& dashes) {
  const auto* const list = DynamicTo<CssValueList>(&dashes);
  return list && std::ranges::any_of(*list, [](const auto& dash) {
           const auto* const length = DynamicTo<CssPrimitiveValue>(dash.get());
           return length && length->HasPercentage();
         });
}

// Returns true if the stroke style would make this object have relative
// lengths i.e. lengths as percentage of the viewport.
bool ComputeStrokeHasRelativeLengths(const ComputedStyle& style) {
  if (style.StrokeWidth().HasPercent() ||
      style.StrokeDashOffset().HasPercent()) {
    return true;
  }
  return style.StrokeDashArray() && HasPercentage(*style.StrokeDashArray());
}

bool CanUseSimpleStrokeApproximation(GeometryType geometry_type) {
  return geometry_type == GeometryType::kRectangle ||
         geometry_type == GeometryType::kRoundedRectangle ||
         geometry_type == GeometryType::kEllipse ||
         geometry_type == GeometryType::kCircle;
}

bool CanHaveMiters(GeometryType geometry_type) {
  return geometry_type == GeometryType::kPath;
}

bool CanHaveMitersOrCaps(GeometryType geometry_type) {
  return geometry_type == GeometryType::kPath ||
         geometry_type == GeometryType::kLine;
}

}  // namespace

LayoutSVGShape::LayoutSVGShape(SVGGeometryElement* element)
    : LayoutSVGModelObject(element, SvgType::kShape) {}

LayoutSVGShape::~LayoutSVGShape() = default;

SVGGeometryElement& LayoutSVGShape::GetGeometryElement() const {
  return static_cast<SVGGeometryElement&>(*GetElement());
}

void LayoutSVGShape::SetNeedsTransformUpdate() {
  needs_transform_update_ = true;
}

bool LayoutSVGShape::HasNonScalingStroke() const {
  return Style().VectorEffect() == EVectorEffect::kNonScalingStroke;
}

AffineTransform LayoutSVGShape::ComputeRootTransform() const {
  AffineTransform transform;
  svg_layout_support::ComputeTransformToSVGRoot(*this, transform);
  return transform;
}

AffineTransform LayoutSVGShape::ComputeNonScalingStrokeTransform() const {
  // Compute the CTM to the SVG root. This should probably be the CTM all the
  // way to the "canvas" of the page ("host" coordinate system), but with our
  // current approach of applying/painting non-scaling-stroke, that can break in
  // unpleasant ways (see crbug.com/747708 for an example.)
  AffineTransform transform;
  transform.Scale(1 / Style().EffectiveZoom())
      .PreConcat(ComputeRootTransform());
  return transform;
}

gfx::RectF LayoutSVGShape::ObjectBoundingBox() const {
  return fill_bounding_box_;
}

gfx::RectF LayoutSVGShape::DecoratedBoundingBox() const {
  return decorated_bounding_box_;
}

AffineTransform LayoutSVGShape::LocalToSVGParentTransform() const {
  return local_transform_;
}

AffineTransform LayoutSVGShape::LocalSVGTransform() const {
  return local_transform_;
}

void LayoutSVGShape::StyleDidChange(const ComputedStyle* old_style,
                                    const ComputedStyle& new_style) {
  LayoutSVGModelObject::StyleDidChange(old_style, new_style);

  // StyleDifference::NeedsFullLayout().
  if (SelfNeedsFullLayout()) {
    needs_boundaries_update_ = true;
  }

  transform_uses_reference_box_ =
      transform_helper::DependsOnReferenceBox(new_style);
  if (old_style) {
    // Most of the stroke attributes (caps, joins, miters, width, etc.) will
    // cause a re-layout which will clear the stroke-path cache; however, there
    // are a couple of additional properties that *won't* cause a layout, but
    // are significant enough to require invalidating the cache.
    if (old_style->StrokeDashOffset() != new_style.StrokeDashOffset() ||
        !base::ValuesEquivalent(old_style->StrokeDashArray(),
                                new_style.StrokeDashArray())) {
      stroke_path_cache_.reset();
    }

    if (transform_uses_reference_box_ &&
        transform_helper::CheckReferenceBoxDependencies(*old_style,
                                                        new_style)) {
      SetNeedsTransformUpdate();
    }
  }
  stroke_depends_on_viewport_ = ComputeStrokeHasRelativeLengths(new_style);
}

void LayoutSVGShape::ClearPath() {
  path_.reset();
  stroke_path_cache_.reset();
}

const Path& LayoutSVGShape::CreatePath() {
  path_ = std::make_unique<Path>(GetGeometryElement().AsPath());
  return *path_;
}

void LayoutSVGShape::EnsurePath() {
  if (!path_) {
    CreatePath();
  }
}

gfx::RectF LayoutSVGShape::ApproximateStrokeBoundingBox(
    const gfx::RectF& shape_bounds) const {
  gfx::RectF stroke_box = shape_bounds;

  // Implementation of
  // https://drafts.fxtf.org/css-masking/#compute-stroke-bounding-box
  // except that we ignore whether the stroke is none.

  const float stroke_width = StrokeWidthFor(*this);
  if (stroke_width <= 0) {
    return stroke_box;
  }

  float delta = stroke_width / 2;
  if (CanHaveMitersOrCaps(geometry_type_)) {
    const ComputedStyle& style = Style();
    const bool has_square_caps = style.CapStyle() == kSquareCap;
    if (CanHaveMiters(geometry_type_) && style.JoinStyle() == kMiterJoin) {
      const float miter = style.StrokeMiterLimit();
      if (miter < std::numbers::sqrt2 && has_square_caps) {
        delta *= std::numbers::sqrt2;
      } else {
        delta *= std::max(miter, 1.0f);
      }
    } else if (has_square_caps) {
      delta *= std::numbers::sqrt2;
    }
  }
  stroke_box.Outset(delta);
  return stroke_box;
}

gfx::RectF LayoutSVGShape::HitTestStrokeBoundingBox() const {
  if (svg_layout_support::HasStroke(Style())) {
    return decorated_bounding_box_;
  }
  return ApproximateStrokeBoundingBox(fill_bounding_box_);
}

gfx::RectF LayoutSVGShape::StrokeBoundingBox() const {
  if (!svg_layout_support::HasStroke(Style()) || IsShapeEmpty()) {
    return fill_bounding_box_;
  }
  // If no Path object has been created for the shape, assume that it is
  // 'simple' and thus the approximation is accurate.
  if (!path_) {
    DCHECK(CanUseSimpleStrokeApproximation(geometry_type_));
    return ApproximateStrokeBoundingBox(fill_bounding_box_);
  }
  // "...set box to be the union of box and the tightest rectangle in
  // coordinate system space that contains the stroke shape of the element,
  // with the assumption that the element has no dash pattern."
  //
  // (https://www.w3.org/TR/SVG2/coords.html#TermStrokeBoundingBox)
  return gfx::UnionRects(
      fill_bounding_box_,
      path_->StrokeBoundingRect(
          svg_layout_support::StrokeDataWithoutDashesFor(*this)));
}

bool LayoutSVGShape::ShapeDependentStrokeContains(
    const HitTestLocation& location) {
  if (!stroke_path_cache_) {
    const Path* path = path_.get();
    AffineTransform root_transform;
    if (HasNonScalingStroke()) {
      // Un-scale to get back to the root-transform (cheaper than re-computing
      // the root transform from scratch).
      root_transform.Scale(Style().EffectiveZoom())
          .PreConcat(non_scaling_stroke_->transform);
      path = &non_scaling_stroke_->path;
    } else {
      root_transform = ComputeRootTransform();
    }

    // DashScaleFactor().
    const float dash_scale_factor =
        Style().StrokeDashArray() ? GetGeometryElement().PathLengthScaleFactor()
                                  : 1;
    stroke_path_cache_ = std::make_unique<Path>(path->StrokePath(
        svg_layout_support::StrokeDataFor(*this, dash_scale_factor),
        root_transform));
  }

  AffineTransform host_space_transform;
  if (HasNonScalingStroke()) {
    host_space_transform = non_scaling_stroke_->transform;
  }
  const TransformedHitTestLocation host_space_location(
      location, host_space_transform,
      TransformedHitTestLocation::kDontComputeInverse);
  return host_space_location->Intersects(*stroke_path_cache_,
                                         WindRule::kNonZero);
}

bool LayoutSVGShape::ShapeDependentFillContains(const HitTestLocation& location,
                                                WindRule fill_rule) const {
  return location.Intersects(*path_, fill_rule);
}

bool LayoutSVGShape::FillContains(const HitTestLocation& location,
                                  bool requires_fill,
                                  WindRule fill_rule) const {
  if (!location.Intersects(fill_bounding_box_)) {
    return false;
  }

  if (requires_fill &&
      !svg_resources::HasPaintServer(*this, Style().FillPaint())) {
    return false;
  }

  return ShapeDependentFillContains(location, fill_rule);
}

bool LayoutSVGShape::StrokeContains(const HitTestLocation& location,
                                    bool requires_stroke) {
  // "A zero value causes no stroke to be painted."
  if (Style().StrokeWidth().IsZero()) {
    return false;
  }

  if (requires_stroke) {
    if (!location.Intersects(DecoratedBoundingBox())) {
      return false;
    }

    if (!svg_resources::HasPaintServer(*this, Style().StrokePaint())) {
      return false;
    }
  } else if (!location.Intersects(HitTestStrokeBoundingBox())) {
    return false;
  }
  return ShapeDependentStrokeContains(location);
}

SVGLayoutResult LayoutSVGShape::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  if (layout_info.viewport_changed) {
    if (geometry_depends_on_viewport_) {
      SetNeedsShapeUpdate();
    } else if (stroke_depends_on_viewport_) {
      needs_boundaries_update_ = true;
    }
  }

  // The cached stroke may be affected by the ancestor transform, and so needs
  // to be cleared regardless of whether the shape or bounds have changed.
  stroke_path_cache_.reset();

  // Update the object bounds of the shape.
  bool bbox_changed = false;
  if (needs_shape_update_) {
    gfx::RectF new_object_bounding_box = UpdateShapeFromElement();
    ClampBoundsToFinite(new_object_bounding_box);
    bbox_changed = fill_bounding_box_ != new_object_bounding_box;
    fill_bounding_box_ = new_object_bounding_box;
    needs_shape_update_ = false;
    needs_boundaries_update_ = true;
  }

  bool bounds_changed = UpdateAfterSVGLayout(layout_info, bbox_changed);

  if (needs_boundaries_update_) {
    // Blink adds the bounds of markers here (svg_markers.h).
    decorated_bounding_box_ =
        IsShapeEmpty() ? fill_bounding_box_ : CalculateStrokeBoundingBox();
    needs_boundaries_update_ = false;
    bounds_changed = true;
  }

  const bool has_viewport_dependence =
      geometry_depends_on_viewport_ || stroke_depends_on_viewport_ ||
      (transform_uses_reference_box_ &&
       Style().TransformBox() == ETransformBox::kViewBox);

  ClearNeedsLayout();
  return {.bounds_changed = bounds_changed,
          .has_viewport_dependence = has_viewport_dependence};
}

bool LayoutSVGShape::UpdateAfterSVGLayout(const SVGLayoutInfo& layout_info,
                                          bool bbox_changed) {
  if (!needs_transform_update_ && transform_uses_reference_box_) {
    needs_transform_update_ =
        CheckForImplicitTransformChange(layout_info, bbox_changed);
  }
  bool updated_transform = false;
  if (needs_transform_update_) {
    local_transform_ = transform_helper::ComputeTransform(
        *this, transform_helper::ComputeReferenceBox(*this));
    needs_transform_update_ = false;
    updated_transform = true;
  }
  // The non-scaling-stroke transform depends on the local transform,
  // which in turn may depend on the object bounding box, thus we
  // can't update the non-scaling-stroke data before any of those have
  // been computed.
  //
  // We always do this because the non-scaling-stroke transform
  // depends on ancestor transforms. For the same reason we'll also
  // need to update the (stroke) bounds as a result.
  if (HasNonScalingStroke() && !IsShapeEmpty()) {
    UpdateNonScalingStroke();
    needs_boundaries_update_ = true;
    return true;
  }
  return updated_transform;
}

void LayoutSVGShape::UpdateNonScalingStroke() {
  const AffineTransform transform = ComputeNonScalingStrokeTransform();

  // For non-scaling-stroke we need to have a Path representation, so
  // create one here if needed.
  const Path& path = path_ ? *path_ : CreatePath();
  non_scaling_stroke_ = std::make_unique<NonScalingStroke>(
      transform.IsIdentity()
          ? path
          : PathBuilder(path).Transform(transform).Finalize(),
      transform);
}

gfx::RectF LayoutSVGShape::CalculateStrokeBoundingBox() const {
  if (!svg_layout_support::HasStroke(Style())) {
    return fill_bounding_box_;
  }
  if (HasNonScalingStroke()) {
    return CalculateNonScalingStrokeBoundingBox();
  }
  return ApproximateStrokeBoundingBox(fill_bounding_box_);
}

gfx::RectF LayoutSVGShape::CalculateNonScalingStrokeBoundingBox() const {
  DCHECK(non_scaling_stroke_);
  gfx::RectF stroke_bounding_box = fill_bounding_box_;
  const AffineTransform& transform = non_scaling_stroke_->transform;
  if (transform.IsInvertible()) {
    stroke_bounding_box.Union(
        transform.Inverse().MapRect(ApproximateStrokeBoundingBox(
            non_scaling_stroke_->path.BoundingRect())));
  }
  return stroke_bounding_box;
}

bool LayoutSVGShape::NodeAtPoint(HitTestResult& result,
                                 const HitTestLocation& hit_test_location,
                                 const PhysicalOffset& accumulated_offset,
                                 HitTestPhase phase) {
  DCHECK(accumulated_offset == PhysicalOffset());
  // We only draw in the foreground phase, so we only hit-test then.
  if (phase != HitTestPhase::kForeground) {
    return false;
  }
  if (IsShapeEmpty()) {
    return false;
  }
  const ComputedStyle& style = Style();
  const HitTestRequest& request = result.GetHitTestRequest();
  const PointerEventsHitRules hit_rules = PointerEventsHitRulesFor(
      SvgHitTesting::kGeometry, request, style.UsedPointerEvents());
  if (hit_rules.require_visible &&
      style.Visibility() != EVisibility::kVisible) {
    return false;
  }

  const TransformedHitTestLocation local_location(hit_test_location,
                                                  LocalToSVGParentTransform());
  if (!local_location) {
    return false;
  }
  if (style.ClipPath() && !HitTestClipPath(*this, *local_location)) {
    return false;
  }

  if (HitTestShape(request, *local_location, hit_rules)) {
    UpdateHitTestResult(
        *this, result,
        PhysicalOffset::FromPointFRound(local_location->TransformedPoint()));
    gfx::RectF bounds;
    if (request.IsHitTestVisualOverflow()) [[unlikely]] {
      bounds = svg_layout_support::ApplyFiltersToRect(
          *this, DecoratedBoundingBoxWithMarkers(*this));
    } else if (hit_rules.can_hit_bounding_box) {
      bounds = ObjectBoundingBox();
    }
    if (result.AddNodeToListBasedTestResult(
            GetElement(), *local_location,
            PhysicalRect::EnclosingRect(bounds)) == kStopHitTesting) {
      return true;
    }
  }

  return false;
}

bool LayoutSVGShape::HitTestShape(const HitTestRequest& request,
                                  const HitTestLocation& local_location,
                                  const PointerEventsHitRules& hit_rules) {
  if (request.IsHitTestVisualOverflow()) [[unlikely]] {
    return local_location.Intersects(svg_layout_support::ApplyFiltersToRect(
        *this, DecoratedBoundingBoxWithMarkers(*this)));
  }

  if (hit_rules.can_hit_bounding_box &&
      local_location.Intersects(ObjectBoundingBox())) {
    return true;
  }

  const ComputedStyle& style = Style();
  if (hit_rules.can_hit_stroke &&
      (svg_layout_support::HasStroke(style) || !hit_rules.require_stroke) &&
      StrokeContains(local_location, hit_rules.require_stroke)) {
    return true;
  }
  const WindRule fill_rule =
      request.SvgClipContent() ? style.ClipRule() : style.FillRule();
  return hit_rules.can_hit_fill &&
         (svg_layout_support::HasFill(style) || !hit_rules.require_fill) &&
         FillContains(local_location, hit_rules.require_fill, fill_rule);
}

}  // namespace mitto
