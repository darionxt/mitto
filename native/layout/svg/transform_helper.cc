// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/svg/transform_helper.h"

#include <algorithm>
#include <variant>

#include "base/notreached.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/transform_operations.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"

namespace mitto {

namespace {

bool StrokeBoundingBoxMayHaveChanged(const ComputedStyle& old_style,
                                     const ComputedStyle& style) {
  return old_style.StrokeWidth() != style.StrokeWidth() ||
         old_style.CapStyle() != style.CapStyle() ||
         old_style.StrokeMiterLimit() != style.StrokeMiterLimit() ||
         old_style.JoinStyle() != style.JoinStyle();
}

bool TransformOriginIsFixed(const ComputedStyle& style) {
  // If the transform box is view-box and the transform origin is absolute,
  // then is does not depend on the reference box. For fill-box, the origin
  // will always move with the bounding box.
  return style.TransformBox() == ETransformBox::kViewBox &&
         style.GetTransformOrigin().x.IsFixed() &&
         style.GetTransformOrigin().y.IsFixed();
}

// TransformOperation::BoxSizeDependencies(), which only a translation has.
bool DependsOnBoxSize(const TransformOperation& operation) {
  const auto* const translate =
      std::get_if<TransformOperation::Translate>(&operation.parts);
  return translate && (translate->x.HasPercent() || translate->y.HasPercent());
}

}  // namespace

namespace transform_helper {

bool DependsOnReferenceBox(const ComputedStyle& style) {
  // We're passing kExcludeMotionPath here because we're checking that
  // explicitly later.
  if (!TransformOriginIsFixed(style) &&
      style.RequireTransformOrigin(ComputedStyle::kIncludeTransformOrigin,
                                   ComputedStyle::kExcludeMotionPath)) {
    return true;
  }
  if (std::ranges::any_of(style.Transform(), DependsOnBoxSize)) {
    return true;
  }
  if (style.Translate() && DependsOnBoxSize(style.Translate()->data)) {
    return true;
  }
  return style.HasOffset();
}

bool CheckReferenceBoxDependencies(const ComputedStyle& old_style,
                                   const ComputedStyle& style) {
  // Changes to fill-box and view-box are handled by the
  // `CheckForImplicitTransformChange()` implementations.
  if (style.UsedTransformBox(ComputedStyle::TransformBoxContext::kSvg) !=
      ETransformBox::kStrokeBox) {
    return false;
  }
  return StrokeBoundingBoxMayHaveChanged(old_style, style);
}

gfx::RectF ComputeReferenceBox(const LayoutObject& object) {
  const ComputedStyle& style = object.Style();
  gfx::RectF reference_box;
  switch (style.UsedTransformBox(ComputedStyle::TransformBoxContext::kSvg)) {
    case ETransformBox::kFillBox:
      reference_box = object.ObjectBoundingBox();
      break;
    case ETransformBox::kStrokeBox:
      reference_box = object.StrokeBoundingBox();
      break;
    case ETransformBox::kViewBox:
      reference_box.set_size(SVGViewportResolver(object).ResolveViewport());
      break;
    case ETransformBox::kContentBox:
    case ETransformBox::kBorderBox:
      NOTREACHED();
  }
  reference_box.Scale(style.EffectiveZoom());
  return reference_box;
}

AffineTransform ComputeTransform(const LayoutObject& object,
                                 const gfx::RectF& reference_box) {
  const ComputedStyle& style = object.Style();
  if (!style.HasTransform()) {
    return AffineTransform();
  }
  // CSS transforms operate with pre-scaled lengths. To make this work with SVG
  // (which applies the zoom factor globally, at the root level) we
  //
  //  * pre-scale the reference box (to bring it into the same space as the
  //    other CSS values) (Handled by ComputeReferenceBox)
  //  * invert the zoom factor (to effectively compute the CSS transform under
  //    a 1.0 zoom)
  //
  // Note: objectBoundingBox is an empty rect for elements like pattern or
  // clipPath. See
  // https://svgwg.org/svg2-draft/coords.html#ObjectBoundingBoxUnits
  gfx::Transform transform;
  ApplyTransform(style, transform, /*box=*/nullptr, reference_box,
                 ComputedStyle::kIncludeTransformOperations,
                 ComputedStyle::kIncludeTransformOrigin,
                 ComputedStyle::kIncludeMotionPath,
                 ComputedStyle::kIncludeIndependentTransformProperties);
  const float zoom = style.EffectiveZoom();
  if (zoom != 1) {
    transform.Zoom(1 / zoom);
  }
  // Flatten any 3D transform.
  return AffineTransform::FromTransform(transform);
}

}  // namespace transform_helper

SVGTransformChange SVGTransformChangeDetector::ComputeChange(
    const AffineTransform& current) const {
  if (current == previous_transform_) {
    return SVGTransformChange::kNone;
  }
  if (current.XScaleSquared() == previous_transform_.XScaleSquared() &&
      current.YScaleSquared() == previous_transform_.YScaleSquared()) {
    return SVGTransformChange::kScaleInvariant;
  }
  return SVGTransformChange::kFull;
}

}  // namespace mitto
