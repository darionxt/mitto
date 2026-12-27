// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root.cc

#include "mitto/layout/svg/layout_svg_root.h"

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/memory/values_equivalent.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/window.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/layout_embedded_content.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

LayoutSVGRoot::LayoutSVGRoot(SVGSVGElement* element) : LayoutReplaced(element) {
  SetSvgType(SvgType::kRoot);
}

LayoutSVGRoot::~LayoutSVGRoot() = default;

void LayoutSVGRoot::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(content_);
  LayoutReplaced::Trace(visitor);
}

const char* LayoutSVGRoot::GetName() const {
  return "LayoutSVGRoot";
}

SVGSVGElement& LayoutSVGRoot::GetSVGElement() const {
  return static_cast<SVGSVGElement&>(*GetElement());
}

NaturalSizingInfo LayoutSVGRoot::UnscaledNaturalSizingInfo() const {
  // https://www.w3.org/TR/SVG/coords.html#IntrinsicSizing

  SVGSVGElement& svg = GetSVGElement();
  const std::optional<float> natural_width = svg.IntrinsicWidth();
  const std::optional<float> natural_height = svg.IntrinsicHeight();

  NaturalSizingInfo sizing_info;
  sizing_info.size =
      gfx::SizeF(natural_width.value_or(0), natural_height.value_or(0));
  sizing_info.has_width = natural_width.has_value();
  sizing_info.has_height = natural_height.has_value();

  if (!sizing_info.size.IsEmpty()) {
    sizing_info.aspect_ratio = sizing_info.size;
  } else {
    // The viewBox can only yield a natural ratio, not a natural size.
    sizing_info.aspect_ratio = svg.CurrentViewBoxRect().size();
  }
  return sizing_info;
}

PhysicalNaturalSizingInfo LayoutSVGRoot::GetNaturalDimensions() const {
  NaturalSizingInfo sizing_info = UnscaledNaturalSizingInfo();
  sizing_info.size.Scale(Style().EffectiveZoom());
  return PhysicalNaturalSizingInfo::FromSizingInfo(sizing_info);
}

LayoutEmbeddedObject* LayoutSVGRoot::BoxAroundSVGDocument() const {
  const Document& document = GetSVGElement().GetDocument();
  if (!IsDocumentElement() || !document.IsSVGDocument()) {
    return nullptr;
  }
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  const HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  // If our frame has an owner layoutObject, we're embedded through eg.
  // object/embed/iframe, but we only negotiate if we're in an SVG document
  // inside a embedded object (object/embed).
  return owner ? DynamicTo<LayoutEmbeddedObject>(owner->GetLayoutObject())
               : nullptr;
}

bool LayoutSVGRoot::IsEmbeddedThroughFrameContainingSVGDocument() const {
  return BoxAroundSVGDocument();
}

void LayoutSVGRoot::LayoutRoot(const PhysicalRect& content_rect) {
  DCHECK(NeedsLayout());

  const PhysicalSize old_content_size = PhysicalContentBoxRect(*this).size;
  const base::AutoReset<std::optional<PhysicalSize>> new_content_size(
      &new_content_size_, content_rect.size);

  // The local-to-border-box transform is a function with the following as
  // input:
  //
  //  * effective zoom
  //  * contentWidth/Height
  //  * viewBox
  //  * border + padding
  //  * currentTranslate
  //  * currentScale
  //
  // Which means that |transform_change| will notice a change to the scale from
  // any of these.
  const SVGTransformChange transform_change =
      BuildLocalToBorderBoxTransform(content_rect);

  // The scale factor from the local-to-border-box transform is all that our
  // scale-dependent descendants care about.
  //
  // SelfNeedsFullLayout() will cover changes to one (or more) of viewBox,
  // current{Scale,Translate}, decorations and 'overflow'.
  content_.Layout(
      {.scale_factor_changed = transform_change == SVGTransformChange::kFull,
       .viewport_changed =
           SelfNeedsFullLayout() || old_content_size != content_rect.size});
}

bool LayoutSVGRoot::ShouldApplyObjectViewBox() const {
  return false;
}

void LayoutSVGRoot::IntrinsicSizingInfoChanged() {
  SetIntrinsicLogicalWidthsDirty();
  if (LayoutEmbeddedObject* const box = BoxAroundSVGDocument()) {
    // HTMLPlugInElement::NaturalSizingInfoChanged().
    box->NaturalSizeChanged();
  }
}

LayoutObjectChildList* LayoutSVGRoot::VirtualChildren() {
  return &content_.Children();
}

const LayoutObjectChildList* LayoutSVGRoot::VirtualChildren() const {
  return &content_.Children();
}

bool LayoutSVGRoot::IsChildAllowed(LayoutObject* child,
                                   const ComputedStyle& style) const {
  return SVGContentContainer::IsChildAllowed(*child);
}

void LayoutSVGRoot::RemoveChild(LayoutObject* child) {
  LayoutReplaced::RemoveChild(child);
  content_.MarkBoundsDirtyFromRemovedChild();
}

AffineTransform LayoutSVGRoot::LocalToSVGParentTransform() const {
  const PhysicalOffset location = PhysicalLocation();
  return AffineTransform::Translation(location.left.Round(),
                                      location.top.Round()) *
         local_to_border_box_transform_;
}

void LayoutSVGRoot::SetNeedsTransformUpdate() {
  // Each layout of it builds the transform again.
}

gfx::RectF LayoutSVGRoot::ViewBoxRect() const {
  return GetSVGElement().CurrentViewBoxRect();
}

gfx::SizeF LayoutSVGRoot::ViewportSize() const {
  const PhysicalSize viewport_size = new_content_size_
                                         ? *new_content_size_
                                         : PhysicalContentBoxRect(*this).size;
  const float zoom = Style().EffectiveZoom();
  return gfx::SizeF(viewport_size.width / zoom, viewport_size.height / zoom);
}

gfx::RectF LayoutSVGRoot::ObjectBoundingBox() const {
  return content_.ObjectBoundingBox();
}

gfx::RectF LayoutSVGRoot::DecoratedBoundingBox() const {
  return content_.DecoratedBoundingBox();
}

OverflowClipAxes LayoutSVGRoot::GetOverflowClipAxes() const {
  // svg document roots are always clipped. When the svg is stand-alone
  // (IsDocumentElement() == true) the viewport clipping should always be
  // applied, noting that the window scrollbars should be hidden if
  // overflow=hidden.
  if (IsDocumentElement()) {
    return kOverflowClipBothAxis;
  }

  // Use the default code-path which computes overflow based on `overflow`,
  // `overflow-clip-margin` and paint containment if all these properties are
  // respected on svg elements similar to other replaced elements.
  if (RespectsCSSOverflow()) {
    return LayoutReplaced::GetOverflowClipAxes();
  }

  // the outermost svg is clipped if auto.
  if (Style().OverflowX() == EOverflow::kHidden ||
      Style().OverflowX() == EOverflow::kAuto ||
      Style().OverflowX() == EOverflow::kScroll ||
      Style().OverflowX() == EOverflow::kClip) {
    return kOverflowClipBothAxis;
  }

  return LayoutReplaced::GetOverflowClipAxes();
}

bool LayoutSVGRoot::HitTestChildren(HitTestResult& result,
                                    const HitTestLocation& hit_test_location,
                                    const PhysicalOffset& accumulated_offset,
                                    HitTestPhase phase) const {
  const HitTestLocation local_border_box_location(hit_test_location,
                                                  -accumulated_offset);
  const TransformedHitTestLocation local_location(local_border_box_location,
                                                  LocalToBorderBoxTransform());
  return local_location && content_.HitTest(result, *local_location, phase);
}

void LayoutSVGRoot::IntersectChildren(HitTestResult& result,
                                      const HitTestLocation& location) const {
  content_.HitTest(result, location, HitTestPhase::kForeground);
}

void LayoutSVGRoot::StyleDidChange(const ComputedStyle* old_style,
                                   const ComputedStyle& new_style) {
  LayoutReplaced::StyleDidChange(old_style, new_style);

  // Without an old style, it is new, as in SVGSVGElement::AttachLayoutTree().
  if (!old_style || StyleChangeAffectsIntrinsicSize(*old_style)) {
    IntrinsicSizingInfoChanged();
  }
}

bool LayoutSVGRoot::IntrinsicSizeIsFontMetricsDependent() const {
  SVGSVGElement& svg = GetSVGElement();
  return svg.Width()->BaseValue().IsFontRelative() ||
         svg.Height()->BaseValue().IsFontRelative();
}

bool LayoutSVGRoot::StyleChangeAffectsIntrinsicSize(
    const ComputedStyle& old_style) const {
  const ComputedStyle& style = Style();
  // If the writing mode changed from a horizontal mode to a vertical
  // mode, or vice versa, then our intrinsic dimensions will have
  // changed.
  if (old_style.IsHorizontalWritingMode() != style.IsHorizontalWritingMode()) {
    return true;
  }
  // If our intrinsic dimensions depend on font metrics (by using 'em', 'ex' or
  // any other font-relative unit), any changes to the font may change said
  // dimensions.
  return IntrinsicSizeIsFontMetricsDependent() &&
         !base::ValuesEquivalent(old_style.GetFont(), style.GetFont());
}

// LayoutBox methods will expect coordinates w/o any transforms in coordinates
// relative to our borderBox origin.  This method gives us exactly that.
SVGTransformChange LayoutSVGRoot::BuildLocalToBorderBoxTransform(
    const PhysicalRect& content_rect) {
  const SVGTransformChangeDetector change_detector(
      local_to_border_box_transform_);
  SVGSVGElement& svg = GetSVGElement();
  const float scale = Style().EffectiveZoom();
  const gfx::SizeF content_size(content_rect.size.width / scale,
                                content_rect.size.height / scale);
  local_to_border_box_transform_ = svg.ViewBoxToViewTransform(content_size);

  const gfx::Vector2dF translate = svg.CurrentTranslateOffset();
  AffineTransform view_to_border_box_transform(
      scale, 0, 0, scale, content_rect.offset.left + translate.x(),
      content_rect.offset.top + translate.y());
  view_to_border_box_transform.Scale(svg.CurrentScale());
  local_to_border_box_transform_.PostConcat(view_to_border_box_transform);
  return change_detector.ComputeChange(local_to_border_box_transform_);
}

}  // namespace mitto
