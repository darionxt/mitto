// Copyright 2016 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2004, 2005, 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2011 Dirk Schulze <krit@webkit.org>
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
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_resource_clipper.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_resource_clipper.cc
// Upstream: third_party/blink/renderer/core/paint/clip_path_clipper.cc
// Upstream: third_party/blink/renderer/core/paint/geometry_box_utils.cc

#include "mitto/layout/clip_path_clipper.h"

#include <stdint.h>

#include <optional>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/dom/node.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_use_element.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/contoured_rect.h"
#include "mitto/geometry/infinite_int_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/contoured_border_geometry.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_phase.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/svg/layout_svg_hidden_container.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_resources.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/basic_shape_path.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

PhysicalRect BorderBoxRect(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    // If the box is fragment-less return an empty box.
    if (!box->PhysicalFragmentCount()) {
      return PhysicalRect();
    }
    return PhysicalBorderBoxRect(*box);
  }

  // The spec doesn't say what to do if there are multiple lines. Gecko uses the
  // first fragment in that case. We'll do the same here.
  // See: https://crbug.com/641907
  const auto& layout_inline = To<LayoutInline>(object);
  if (layout_inline.IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveTo(layout_inline);
    if (cursor) {
      return cursor.Current().RectInContainerFragment();
    }
  }
  return PhysicalRect();
}

// LayoutBox::ContentLogicalWidth() of the block that holds an inline box.
LayoutUnit ContainingBlockContentInlineSize(const LayoutInline& inline_box) {
  const LayoutBox& container = *inline_box.ContainingBlock();
  const PhysicalSize size = PhysicalContentBoxRect(container).size;
  return container.Style().IsHorizontalWritingMode() ? size.width : size.height;
}

PhysicalBoxStrut BorderOutsets(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->BorderOutsets();
  }
  const ComputedStyle& style = object.Style();
  return {LayoutUnit(style.BorderTopWidth()),
          LayoutUnit(style.BorderRightWidth()),
          LayoutUnit(style.BorderBottomWidth()),
          LayoutUnit(style.BorderLeftWidth())};
}

PhysicalBoxStrut PaddingOutsets(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->PaddingOutsets();
  }
  const ComputedStyle& style = object.Style();
  const LayoutUnit percentage_size =
      ContainingBlockContentInlineSize(To<LayoutInline>(object));
  return {MinimumValueForLength(style.PaddingTop(), percentage_size),
          MinimumValueForLength(style.PaddingRight(), percentage_size),
          MinimumValueForLength(style.PaddingBottom(), percentage_size),
          MinimumValueForLength(style.PaddingLeft(), percentage_size)};
}

PhysicalBoxStrut MarginOutsets(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->PhysicalFragmentCount() ? box->GetPhysicalFragment(0)->Margins()
                                        : PhysicalBoxStrut();
  }
  const ComputedStyle& style = object.Style();
  const LayoutUnit percentage_size =
      ContainingBlockContentInlineSize(To<LayoutInline>(object));
  const auto compute_margin = [&](const Length& margin) -> LayoutUnit {
    if (margin.IsFixed()) {
      return LayoutUnit(margin.Pixels());
    }
    if (margin.IsPercent() || margin.IsCalculated()) {
      return MinimumValueForLength(margin, percentage_size);
    }
    return LayoutUnit();
  };
  return {
      compute_margin(style.MarginTop()), compute_margin(style.MarginRight()),
      compute_margin(style.MarginBottom()), compute_margin(style.MarginLeft())};
}

// GeometryBoxUtils::ReferenceBoxBorderBoxOutsets().
PhysicalBoxStrut ReferenceBoxBorderBoxOutsets(
    CssValueId geometry_box,
    const LayoutBoxModelObject& object) {
  switch (geometry_box) {
    case CssValueId::kPaddingBox:
      return -BorderOutsets(object);
    case CssValueId::kContentBox:
    case CssValueId::kFillBox:
      return -(BorderOutsets(object) + PaddingOutsets(object));
    case CssValueId::kMarginBox:
      return MarginOutsets(object);
    case CssValueId::kBorderBox:
    case CssValueId::kStrokeBox:
    case CssValueId::kViewBox:
      return PhysicalBoxStrut();
    default:
      NOTREACHED();
  }
}

// The three kinds of a computed clip-path.
struct ClipPath {
  STACK_ALLOCATED();

 public:
  // A url(), or null.
  const CssUriValue* reference = nullptr;
  // A basic shape in `geometry_box`, or null for that box alone.
  const CssValue* shape = nullptr;
  CssValueId geometry_box = CssValueId::kBorderBox;
};

ClipPath ClipPathOf(const LayoutObject& object) {
  const CssValue* const value = object.Style().ClipPath();
  DCHECK(value);
  const auto* const list = DynamicTo<CssValueList>(value);
  if (!list) {
    return {.reference = &To<CssUriValue>(*value)};
  }
  // The box alone, or the one after a shape, which the computed value leaves
  // out where it is border-box.
  const auto* const box = DynamicTo<CssIdentifierValue>(&list->Last());
  return {.shape = list->size() == 1 && box ? nullptr : &list->First(),
          .geometry_box = box ? box->value_id() : CssValueId::kBorderBox};
}

// ClipPathClipper::UsesZoomedReferenceBox(): the coordinates of a box in an svg
// are unzoomed, but for those of a <foreignObject>.
bool UsesZoomedReferenceBox(const LayoutObject& object) {
  return !object.IsSVGChild() || object.IsSVGForeignObject();
}

// ClipPathClipper::LocalReferenceBox().
gfx::RectF LocalReferenceBox(const LayoutObject& object) {
  const ClipPath clip_path = ClipPathOf(object);
  if (object.IsSVGChild()) {
    // Use the object bounding box for url() references.
    const gfx::RectF unzoomed_reference_box =
        svg_resources::ReferenceBoxForEffects(
            object, clip_path.reference ? CssValueId::kFillBox
                                        : clip_path.geometry_box);
    return UsesZoomedReferenceBox(object)
               ? gfx::ScaleRect(unzoomed_reference_box,
                                object.Style().EffectiveZoom())
               : unzoomed_reference_box;
  }

  const auto& box = To<LayoutBoxModelObject>(object);
  PhysicalRect reference_box = BorderBoxRect(box);
  reference_box.Expand(
      ReferenceBoxBorderBoxOutsets(clip_path.geometry_box, box));
  return gfx::RectF(reference_box);
}

// ClipPathClipper::RoundedReferenceBox() of a box that is not in an svg.
ContouredRect RoundedReferenceBox(CssValueId geometry_box,
                                  const LayoutBoxModelObject& object) {
  ContouredRect contoured_border_box_rect =
      ContouredBorder(object.Style(), BorderBoxRect(object));
  const gfx::OutsetsF outsets(
      ReferenceBoxBorderBoxOutsets(geometry_box, object));
  if (geometry_box == CssValueId::kMarginBox) {
    contoured_border_box_rect.OutsetWithCornerCorrection(outsets);
  } else {
    contoured_border_box_rect.Outset(outsets);
  }
  return contoured_border_box_rect;
}

// nullopt for a shape without an outline.
std::optional<Path> GetPathWithObjectZoom(
    const CssValue& shape,
    const gfx::RectF& reference_box,
    const LayoutObject& reference_box_object) {
  const float zoom = reference_box_object.Style().EffectiveZoom();
  if (UsesZoomedReferenceBox(reference_box_object)) {
    return GetBasicShapePath(shape, reference_box, zoom);
  }
  const std::optional<Path> path =
      GetBasicShapePath(shape, gfx::ScaleRect(reference_box, zoom), zoom);
  if (!path || zoom == 1) {
    return path;
  }
  return PathBuilder(*path)
      .Transform(AffineTransform::MakeScale(1.f / zoom))
      .Finalize();
}

gfx::RectF UnzoomedReferenceBox(const gfx::RectF& reference_box,
                                const LayoutObject& reference_box_object) {
  return UsesZoomedReferenceBox(reference_box_object)
             ? gfx::ScaleRect(
                   reference_box,
                   1.f / reference_box_object.Style().EffectiveZoom())
             : reference_box;
}

bool HasUserSpaceUnits(const LayoutSVGHiddenContainer& clipper) {
  constexpr uint16_t kUserSpaceOnUse = 1;
  return static_cast<SVGClipPathElement*>(clipper.GetElement())
             ->ClipPathUnits()
             ->BaseVal() == kUserSpaceOnUse;
}

AffineTransform UserSpaceToClipPathTransform(
    const LayoutSVGHiddenContainer& clipper,
    const gfx::RectF& reference_box,
    const LayoutObject& reference_box_object) {
  AffineTransform clip_path_transform;
  if (UsesZoomedReferenceBox(reference_box_object)) {
    // If the <clipPath> is using "userspace on use" units, then the origin of
    // the coordinate system is the top-left of the reference box.
    if (HasUserSpaceUnits(clipper)) {
      clip_path_transform.Translate(reference_box.x(), reference_box.y());
    }
    clip_path_transform.Scale(reference_box_object.Style().EffectiveZoom());
  }
  return clip_path_transform;
}

// The box of a child of a <clipPath>, or null for one that doesn't contribute
// to the clip, whose DetermineClipStrategy() is ClipStrategy::kNone: only
// shapes, paths and texts are allowed for clipping, and a <use> that shows one
// of them. The boxes in the clipper's own are not all of its children: those in
// a <g> with `display: contents` are there too.
LayoutObject* BoxForClip(const Node& child) {
  LayoutObject* const object = child.GetLayoutObject();
  if (!object) {
    return nullptr;
  }
  // <use> within <clipPath> have a restricted content model.
  // (https://drafts.fxtf.org/css-masking/#ClipPathElement)
  const LayoutObject* shape = object;
  if (IsSVGElementNamed(&child, u"use")) {
    const SVGGraphicsElement* const shape_element =
        static_cast<const SVGUseElement&>(child)
            .VisibleTargetGraphicsElementForClipping();
    shape = shape_element ? shape_element->GetLayoutObject() : nullptr;
  }
  return shape && shape->Style().Visibility() == EVisibility::kVisible &&
                 (shape->IsSVGShape() || shape->IsSVGText())
             ? object
             : nullptr;
}

// The transform of the coordinates in the <clipPath> to those of `object` that
// it clips, by the unzoomed `reference_box`.
AffineTransform CalculateClipTransform(const LayoutSVGHiddenContainer& clipper,
                                       const gfx::RectF& reference_box) {
  AffineTransform transform =
      clipper.GetElement()->LocalCoordinateSpaceTransform(
          SVGElement::CTMScope::kNearestViewport);
  if (!HasUserSpaceUnits(clipper)) {
    transform.Translate(reference_box.x(), reference_box.y());
    transform.Scale(reference_box.width(), reference_box.height());
  }
  return transform;
}

bool HitTest(const LayoutObject& clip_path_owner,
             const gfx::RectF& reference_box,
             const LayoutObject& reference_box_object,
             const HitTestLocation& location);

// LayoutSVGResourceClipper::HitTestClipContent().
bool HitTestClipContent(const LayoutSVGHiddenContainer& clipper,
                        const gfx::RectF& reference_box,
                        const LayoutObject& reference_box_object,
                        const HitTestLocation& location) {
  const base::AutoReset<bool> use = clipper.Use();
  if (clipper.Style().ClipPath() &&
      !HitTest(clipper, reference_box, reference_box_object, location)) {
    return false;
  }

  const TransformedHitTestLocation local_location(
      location, CalculateClipTransform(clipper, reference_box));
  if (!local_location) {
    return false;
  }

  HitTestResult result(HitTestRequest(HitTestRequest::kSVGClipContent),
                       *local_location);
  for (const Node* child = clipper.GetElement()->FirstChild(); child;
       child = child->NextSibling()) {
    LayoutObject* const box = BoxForClip(*child);
    if (box && box->NodeAtPoint(result, *local_location, PhysicalOffset(),
                                HitTestPhase::kForeground)) {
      return true;
    }
  }
  return false;
}

bool HitTest(const LayoutObject& clip_path_owner,
             const gfx::RectF& reference_box,
             const LayoutObject& reference_box_object,
             const HitTestLocation& location) {
  const ClipPath clip_path = ClipPathOf(clip_path_owner);
  if (clip_path.shape) {
    const std::optional<Path> path = GetPathWithObjectZoom(
        *clip_path.shape, reference_box, reference_box_object);
    return !path || location.Intersects(*path);
  }
  if (!clip_path.reference) {
    // In an svg the box of `reference_box_object` has no round corners, and is
    // the one that its own clip-path names.
    if (reference_box_object.IsSVGChild()) {
      return location.Intersects(reference_box);
    }
    return location.Intersects(
        RoundedReferenceBox(clip_path.geometry_box,
                            To<LayoutBoxModelObject>(reference_box_object)));
  }

  const LayoutSVGHiddenContainer* const clipper =
      svg_resources::ClipperFor(clip_path_owner, clip_path.reference);
  if (!clipper) {
    return true;
  }
  // Transform the HitTestLocation to the <clipPath>s coordinate space - which
  // is not zoomed. Ditto for the reference box.
  const TransformedHitTestLocation unzoomed_location(
      location, UserSpaceToClipPathTransform(*clipper, reference_box,
                                             reference_box_object));
  return HitTestClipContent(
      *clipper, UnzoomedReferenceBox(reference_box, reference_box_object),
      reference_box_object, *unzoomed_location);
}

// LayoutSVGResourceClipper::ResourceBoundingBox().
gfx::RectF ResourceBoundingBox(const LayoutSVGHiddenContainer& clipper,
                               const gfx::RectF& reference_box) {
  const base::AutoReset<bool> use = clipper.Use();
  // This is a rough heuristic to appraise the clip size and doesn't consider
  // clip on clip.
  gfx::RectF local_clip_bounds;
  for (const Node* child = clipper.GetElement()->FirstChild(); child;
       child = child->NextSibling()) {
    if (const LayoutObject* const box = BoxForClip(*child)) {
      local_clip_bounds.Union(box->LocalToSVGParentTransform().MapRect(
          svg_layout_support::VisualRectInLocalSVGCoordinates(*box)));
    }
  }
  return CalculateClipTransform(clipper, reference_box)
      .MapRect(local_clip_bounds);
}

}  // namespace

std::optional<gfx::RectF> LocalClipPathBoundingBox(const LayoutObject& object) {
  if (object.IsText() || !object.Style().ClipPath() ||
      (!object.IsSVGChild() && !HasLayer(object))) {
    return std::nullopt;
  }

  gfx::RectF bounding_box = LocalReferenceBox(object);
  const ClipPath clip_path = ClipPathOf(object);
  if (clip_path.reference) {
    const LayoutSVGHiddenContainer* const clipper =
        svg_resources::ClipperFor(object, clip_path.reference);
    if (!clipper) {
      return std::nullopt;
    }
    bounding_box =
        UserSpaceToClipPathTransform(*clipper, bounding_box, object)
            .MapRect(ResourceBoundingBox(
                *clipper, UnzoomedReferenceBox(bounding_box, object)));
  } else if (clip_path.shape) {
    const std::optional<Path> path =
        GetPathWithObjectZoom(*clip_path.shape, bounding_box, object);
    if (!path) {
      return std::nullopt;
    }
    bounding_box = path->BoundingRect();
  }
  // It also puts an empty one at the origin.
  bounding_box.Intersect(gfx::RectF(InfiniteIntRect()));
  return bounding_box;
}

bool HitTestClipPath(const LayoutObject& object,
                     const HitTestLocation& location) {
  return HitTest(object, LocalReferenceBox(object), object, location);
}

std::optional<gfx::RectF> ClipperBounds(const LayoutObject& object) {
  DCHECK(object.IsSVGChild());
  const LayoutSVGHiddenContainer* const clipper =
      svg_resources::ClipperFor(object, object.Style().ClipPath());
  return clipper ? std::optional(ResourceBoundingBox(
                       *clipper, object.ObjectBoundingBox()))
                 : std::nullopt;
}

}  // namespace mitto
