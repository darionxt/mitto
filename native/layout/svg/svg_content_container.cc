// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/svg/svg_content_container.h"

#include <utility>

#include "base/check.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_container.h"
#include "mitto/layout/svg/layout_svg_foreign_object.h"
#include "mitto/layout/svg/layout_svg_image.h"
#include "mitto/layout/svg/layout_svg_shape.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// Update a bounding box taking into account the validity of the other bounding
// box.
void UpdateObjectBoundingBox(gfx::RectF& object_bounding_box,
                             bool& object_bounding_box_valid,
                             const gfx::RectF& other_bounding_box) {
  if (!object_bounding_box_valid) {
    object_bounding_box = other_bounding_box;
    object_bounding_box_valid = true;
    return;
  }
  object_bounding_box.UnionEvenIfEmpty(other_bounding_box);
}

gfx::RectF ObjectBoundsForPropagation(const LayoutObject& object) {
  gfx::RectF bounds = object.ObjectBoundingBox();
  // The local-to-parent transform for <foreignObject> contains a zoom inverse,
  // so we need to apply zoom to the bounding box that we use for propagation to
  // be in the correct coordinate space.
  if (object.IsSVGForeignObject()) {
    bounds.Scale(object.Style().EffectiveZoom());
  }
  return bounds;
}

bool ShouldForceLayoutChild(const SVGLayoutInfo& layout_info,
                            const LayoutObject& child) {
  return layout_info.force_layout || layout_info.scale_factor_changed ||
         (layout_info.viewport_changed && child.HasViewportDependence());
}

}  // namespace

// static
bool SVGContentContainer::IsChildAllowed(const LayoutObject& child) {
  // https://svgwg.org/svg2-draft/struct.html#ForeignNamespaces
  // the SVG user agent must include the unknown foreign-namespaced elements
  // in the DOM but will ignore and exclude them for rendering purposes.
  //
  // An outermost svg can be a child for a foreign element around it with
  // `display: contents`.
  return child.IsSVGChild() && !child.IsSVGInline() && !child.IsSVGInlineText();
}

// static
bool SVGContentContainer::HasValidBoundingBoxForContainer(
    const LayoutObject& child) {
  if (const auto* const shape = DynamicTo<LayoutSVGShape>(child)) {
    return !shape->IsShapeEmpty();
  }
  if (const auto* const container = DynamicTo<LayoutSVGContainer>(child)) {
    return container->IsObjectBoundingBoxValid() &&
           !container->IsSVGHiddenContainer();
  }
  if (const auto* const text = DynamicTo<LayoutSVGText>(child)) {
    return text->IsObjectBoundingBoxValid();
  }
  if (const auto* const foreign_object =
          DynamicTo<LayoutSVGForeignObject>(child)) {
    return foreign_object->IsObjectBoundingBoxValid();
  }
  if (const auto* const image = DynamicTo<LayoutSVGImage>(child)) {
    return image->IsObjectBoundingBoxValid();
  }
  return false;
}

SVGLayoutResult SVGContentContainer::Layout(const SVGLayoutInfo& layout_info) {
  bool bounds_changed = std::exchange(bounds_dirty_from_removed_child_, false);
  bool has_viewport_dependence = false;

  for (LayoutObject* child = children_.FirstChild(); child;
       child = child->NextSibling()) {
    DCHECK(child->IsSVGChild());
    if (ShouldForceLayoutChild(layout_info, *child)) {
      child->SetNeedsLayout(kMarkOnlyThis);
    }

    if (child->NeedsLayout()) {
      const SVGLayoutResult child_result = child->UpdateSVGLayout(layout_info);
      bounds_changed |= child_result.bounds_changed;
      child->SetHasViewportDependence(child_result.has_viewport_dependence);
    }

    has_viewport_dependence |= child->HasViewportDependence();
  }

  if (bounds_changed) {
    bounds_changed = UpdateBoundingBoxes();
  }
  return {.bounds_changed = bounds_changed,
          .has_viewport_dependence = has_viewport_dependence};
}

bool SVGContentContainer::HitTest(HitTestResult& result,
                                  const HitTestLocation& location,
                                  HitTestPhase phase) const {
  for (LayoutObject* child = children_.LastChild(); child;
       child = child->PreviousSibling()) {
    if (child->NodeAtPoint(result, location, PhysicalOffset(), phase)) {
      return true;
    }
  }
  return false;
}

bool SVGContentContainer::UpdateBoundingBoxes() {
  object_bounding_box_valid_ = false;

  gfx::RectF object_bounding_box;
  gfx::RectF decorated_bounding_box;
  for (const LayoutObject* current = children_.FirstChild(); current;
       current = current->NextSibling()) {
    // Don't include elements that are not rendered.
    if (!HasValidBoundingBoxForContainer(*current)) {
      continue;
    }
    const gfx::Transform transform =
        current->LocalToSVGParentTransform().ToTransform();
    UpdateObjectBoundingBox(
        object_bounding_box, object_bounding_box_valid_,
        transform.MapRect(ObjectBoundsForPropagation(*current)));
    decorated_bounding_box.Union(
        transform.MapRect(current->DecoratedBoundingBox()));
  }

  const bool changed = object_bounding_box_ != object_bounding_box ||
                       decorated_bounding_box_ != decorated_bounding_box;
  object_bounding_box_ = object_bounding_box;
  decorated_bounding_box_ = decorated_bounding_box;
  return changed;
}

gfx::RectF SVGContentContainer::ComputeStrokeBoundingBox() const {
  gfx::RectF stroke_bbox;
  for (const LayoutObject* child = children_.FirstChild(); child;
       child = child->NextSibling()) {
    // Don't include elements that are not rendered.
    if (!HasValidBoundingBoxForContainer(*child)) {
      continue;
    }
    stroke_bbox.Union(child->LocalToSVGParentTransform().ToTransform().MapRect(
        child->StrokeBoundingBox()));
  }
  return stroke_bbox;
}

void SVGContentContainer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
}

}  // namespace mitto
