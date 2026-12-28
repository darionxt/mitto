// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2010 Patrick Gansterer <paroga@paroga.com>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_image.cc

#include "mitto/layout/svg/layout_svg_image.h"

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/svg_image_element.h"
#include "mitto/dom/svg_length_mode.h"
#include "mitto/layout/box_fragment_painter.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/pointer_events_hit_rules.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

LayoutSVGImage::LayoutSVGImage(SVGImageElement* element)
    : LayoutSVGModelObject(element, SvgType::kImage),
      image_resource_(bindings::MakeGarbageCollected<LayoutImageResource>()) {
  image_resource_->Initialize(this);
}

LayoutSVGImage::~LayoutSVGImage() = default;

void LayoutSVGImage::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(image_resource_);
  LayoutSVGModelObject::Trace(visitor);
}

const char* LayoutSVGImage::GetName() const {
  return "LayoutSVGImage";
}

gfx::RectF LayoutSVGImage::ObjectBoundingBox() const {
  return object_bounding_box_;
}

gfx::RectF LayoutSVGImage::StrokeBoundingBox() const {
  return object_bounding_box_;
}

gfx::RectF LayoutSVGImage::DecoratedBoundingBox() const {
  return object_bounding_box_;
}

AffineTransform LayoutSVGImage::LocalToSVGParentTransform() const {
  return local_transform_;
}

AffineTransform LayoutSVGImage::LocalSVGTransform() const {
  return local_transform_;
}

void LayoutSVGImage::SetNeedsTransformUpdate() {
  needs_transform_update_ = true;
}

void LayoutSVGImage::StyleDidChange(const ComputedStyle* old_style,
                                    const ComputedStyle& new_style) {
  // A change of `x`, `y`, `width` or `height` asks for a layout by itself.
  transform_uses_reference_box_ =
      transform_helper::DependsOnReferenceBox(new_style);
  LayoutSVGModelObject::StyleDidChange(old_style, new_style);
}

void LayoutSVGImage::WillBeDestroyed() {
  image_resource_->Shutdown();

  LayoutSVGModelObject::WillBeDestroyed();
}

gfx::SizeF LayoutSVGImage::CalculateObjectSize() const {
  const SVGViewportResolver viewport_resolver(*this);
  const ComputedStyle& style = Style();
  const gfx::Vector2dF style_size = VectorForLengthPair(
      style.Width(), style.Height(), viewport_resolver, style);
  // TODO(https://crbug.com/313072): This needs a bit of work to support
  // intrinsic keywords, calc-size(), etc. values for width and height.
  const bool width_is_auto = style_size.x() < 0 || style.Width().IsAuto();
  const bool height_is_auto = style_size.y() < 0 || style.Height().IsAuto();
  if (!width_is_auto && !height_is_auto) {
    return gfx::SizeF(style_size.x(), style_size.y());
  }

  if (!image_resource_->HasImage() || image_resource_->ErrorOccurred()) {
    return gfx::SizeF(style_size.x(), style_size.y());
  }
  const NaturalSizingInfo sizing_info =
      image_resource_->GetNaturalDimensions(1);
  const gfx::SizeF concrete_object_size = ConcreteObjectSize(
      sizing_info, gfx::SizeF(LayoutReplaced::kDefaultWidth,
                              LayoutReplaced::kDefaultHeight));
  if (width_is_auto && height_is_auto) {
    return concrete_object_size;
  }

  const bool has_intrinsic_ratio = !sizing_info.aspect_ratio.IsEmpty();
  if (height_is_auto) {
    if (has_intrinsic_ratio) {
      return gfx::SizeF(
          style_size.x(),
          ResolveHeightForRatio(style_size.x(), sizing_info.aspect_ratio));
    }
    return gfx::SizeF(style_size.x(), concrete_object_size.height());
  }

  DCHECK(width_is_auto);
  if (has_intrinsic_ratio) {
    return gfx::SizeF(
        ResolveWidthForRatio(style_size.y(), sizing_info.aspect_ratio),
        style_size.y());
  }
  return gfx::SizeF(concrete_object_size.width(), style_size.y());
}

bool LayoutSVGImage::UpdateBoundingBox() {
  const gfx::RectF old_object_bounding_box = object_bounding_box_;

  const SVGViewportResolver viewport_resolver(*this);
  const ComputedStyle& style = Style();
  object_bounding_box_.set_origin(
      PointForLengthPair(style.X(), style.Y(), viewport_resolver, style));
  object_bounding_box_.set_size(CalculateObjectSize());

  return old_object_bounding_box != object_bounding_box_;
}

SVGLayoutResult LayoutSVGImage::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  DCHECK(NeedsLayout());

  bool bounds_changed = UpdateBoundingBox();
  if (UpdateAfterSVGLayout(layout_info, bounds_changed)) {
    bounds_changed = true;
  }

  const ComputedStyle& style = Style();
  const bool has_viewport_dependence =
      (transform_uses_reference_box_ &&
       style.TransformBox() == ETransformBox::kViewBox) ||
      style.Width().HasPercent() || style.Height().HasPercent() ||
      style.X().HasPercent() || style.Y().HasPercent();

  DCHECK(!needs_transform_update_);
  ClearNeedsLayout();
  return {.bounds_changed = bounds_changed,
          .has_viewport_dependence = has_viewport_dependence};
}

bool LayoutSVGImage::UpdateAfterSVGLayout(const SVGLayoutInfo& layout_info,
                                          bool bounds_changed) {
  if (!needs_transform_update_ && transform_uses_reference_box_) {
    needs_transform_update_ =
        CheckForImplicitTransformChange(layout_info, bounds_changed);
  }
  if (!needs_transform_update_) {
    return false;
  }
  local_transform_ = transform_helper::ComputeTransform(
      *this, transform_helper::ComputeReferenceBox(*this));
  needs_transform_update_ = false;
  return true;
}

bool LayoutSVGImage::NodeAtPoint(HitTestResult& result,
                                 const HitTestLocation& hit_test_location,
                                 const PhysicalOffset& accumulated_offset,
                                 HitTestPhase phase) {
  DCHECK(accumulated_offset == PhysicalOffset());
  // We only draw in the foreground phase, so we only hit-test then.
  if (phase != HitTestPhase::kForeground) {
    return false;
  }

  const ComputedStyle& style = Style();
  // The rules of an image are those of a text.
  const PointerEventsHitRules hit_rules =
      PointerEventsHitRulesFor(SvgHitTesting::kText, result.GetHitTestRequest(),
                               style.UsedPointerEvents());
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

  const bool is_visual_overflow =
      result.GetHitTestRequest().IsHitTestVisualOverflow();
  const gfx::RectF bounds =
      is_visual_overflow
          ? svg_layout_support::ApplyFiltersToRect(*this, object_bounding_box_)
          : object_bounding_box_;
  if ((is_visual_overflow || hit_rules.can_hit_fill ||
       hit_rules.can_hit_bounding_box) &&
      local_location->Intersects(bounds)) {
    UpdateHitTestResult(
        *this, result,
        PhysicalOffset::FromPointFRound(local_location->TransformedPoint()));
    if (result.AddNodeToListBasedTestResult(
            GetElement(), *local_location,
            PhysicalRect::EnclosingRect(bounds)) == kStopHitTesting) {
      return true;
    }
  }
  return false;
}

void LayoutSVGImage::ImageChanged() {
  if (CalculateObjectSize() != object_bounding_box_.size()) {
    SetNeedsLayout();
  }
}

}  // namespace mitto
