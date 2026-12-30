// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/paint/css_mask_painter.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_clipper.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/effect_paint_property_node.h
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
// Upstream: third_party/blink/renderer/core/paint/pre_paint_tree_walk.cc
// Upstream: third_party/blink/renderer/core/paint/svg_root_painter.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/geometry_mapper.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/geometry_mapper_transform_cache.cc

#include "mitto/layout/paint_properties.h"

#include <algorithm>
#include <ranges>
#include <utility>
#include <vector>

#include "base/check.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/infinite_int_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/filter_rects.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/svg/layout_svg_foreign_object.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/layout_svg_viewport_container.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/nine_piece_image.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace {

// A box whose `will-change` names one of these gets a layer of the compositor,
// which is on whole pixels.
constexpr CssPropertyId kPreventingSubpixelAccumulation[] = {
    CssPropertyId::kPerspective, CssPropertyId::kRotate, CssPropertyId::kScale,
    CssPropertyId::kTransform, CssPropertyId::kTransformStyle};

// CompositingReasonCombos::kPreventingSubpixelAccumulationReasons.
// Upstream: third_party/blink/renderer/core/paint/compositing/compositing_reason_finder.cc
bool PreventsSubpixelAccumulation(const LayoutObject& object) {
  return object.IsBox() &&
         std::ranges::any_of(kPreventingSubpixelAccumulation,
                             [&object](CssPropertyId id) {
                               return object.Style().HasWillChangeProperty(id);
                             });
}

// The element that holds the frame of `view`'s document, or null.
const HTMLFrameOwnerElement* OwnerOf(const LayoutView& view) {
  const Window* const window = view.GetDocument().DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame ? frame->Owner() : nullptr;
}

// NeedsIsolationNodes().
bool NeedsIsolationNodes(const LayoutObject& object) {
  // Layout view establishes isolation with the exception of local roots (since
  // they are already essentially isolated).
  if (const auto* const view = DynamicTo<LayoutView>(object)) {
    return OwnerLayoutBox(*view);
  }
  // Paint containment establishes isolation.
  // Style & Layout containment also establish isolation.
  return HasLayer(object) && (object.ShouldApplyPaintContainment() ||
                              (object.Style().ContainsStyle() &&
                               object.ShouldApplyLayoutContainment()));
}

// NeedsPaintOffsetTranslation(), of a box that starts a space only while it has
// scrolled, as a user cannot scroll it.
bool StartsSpaceWhileScrolled(const LayoutBox& box) {
  const ScrollableArea* const area = box.GetScrollableArea();
  const Scrollbars* const scrollbars = box.GetScrollbars();
  return area && area->HasScrollNodeWhileScrolled() &&
         box.Style().Resize() == EResize::kNone &&
         !(scrollbars &&
           (scrollbars->HasHorizontal() || scrollbars->HasVertical()));
}

// FragmentPaintPropertyTreeBuilder::CanPropagateSubpixelAccumulation(): what of
// `accumulation` goes on into a box with `transform`, along each axis.
PhysicalOffset PropagatedSubpixelAccumulation(
    PhysicalOffset accumulation,
    const std::optional<gfx::Transform>& transform) {
  if (!transform || transform->IsIdentityOrTranslation()) {
    return accumulation;
  }
  const gfx::Vector2dF scale = transform->IsScaleOrTranslation()
                                   ? transform->To2dScale()
                                   : gfx::Vector2dF();
  if (scale.x() != 1) {
    accumulation.left = LayoutUnit();
  }
  if (scale.y() != 1) {
    accumulation.top = LayoutUnit();
  }
  return accumulation;
}

// SVGRootPainter::TransformToPixelSnappedBorderBox().
AffineTransform TransformToPixelSnappedBorderBox(
    const LayoutSVGRoot& svg_root,
    const PhysicalOffset& paint_offset) {
  const PhysicalSize size = svg_root.StitchedSize();
  const gfx::Rect snapped_size =
      ToPixelSnappedRect(PhysicalRect(paint_offset, size));
  AffineTransform paint_offset_to_border_box =
      AffineTransform::Translation(snapped_size.x(), snapped_size.y());
  // Apply scale adjustment if the SVG root is the document root - i.e it is
  // not an inline SVG.
  if (!size.IsEmpty() && svg_root.IsDocumentElement()) {
    paint_offset_to_border_box.Scale(
        snapped_size.width() / size.width.ToFloat(),
        snapped_size.height() / size.height.ToFloat());
  }
  paint_offset_to_border_box.PreConcat(svg_root.LocalToBorderBoxTransform());
  return paint_offset_to_border_box;
}

// The clip that `object` cuts its contents with, for a box at `paint_offset`:
// NeedsOverflowClip() and FragmentPaintPropertyTreeBuilder::
// UpdateOverflowClip(). Blink's clip by rounded corners is never smaller than
// it. A replaced box other than an outermost svg has nothing in it, but a
// frame's document, whose view cuts it to the same box. That of an outermost
// svg is snapped to whole pixels.
std::optional<gfx::RectF> OverflowClip(const LayoutObject& object,
                                       const PhysicalOffset& paint_offset) {
  if (const auto* const container =
          DynamicTo<LayoutSVGViewportContainer>(object)) {
    if (!svg_layout_support::IsOverflowHidden(container->Style())) {
      return std::nullopt;
    }
    // Clipping is performed in the viewport container's local coordinate space,
    // so take the inverse from viewBox transform.
    return container->ComputeViewboxTransform().Inverse().MapRect(
        container->Viewport());
  }
  const auto* const box = DynamicTo<LayoutBox>(object);
  const bool is_svg_root = IsA<LayoutSVGRoot>(object);
  if (!box || (box->IsLayoutReplaced() && !is_svg_root) ||
      box->GetOverflowClipAxes() == kNoOverflowClip) {
    return std::nullopt;
  }
  PhysicalRect clip_rect = OverflowClipRect(*box);
  clip_rect.Move(paint_offset);
  return is_svg_root ? gfx::RectF(ToPixelSnappedRect(clip_rect))
                     : gfx::RectF(clip_rect);
}

// Whether a mask of `object` clips all that is in it. That of what is in an svg
// doesn't, as Blink's clip there never cuts what shows.
bool HasMaskClip(const LayoutObject& object) {
  return object.Style().HasMask() && HasLayer(object);
}

// ComputedStyle::MaskBoxImageOutsets().
PhysicalBoxStrut MaskBoxImageOutsets(const ComputedStyle& style) {
  const NinePieceImage::Sides& outset = style.MaskBoxImage().Outset();
  return PhysicalBoxStrut(
      NinePieceImage::ComputeOutset(outset.top, style.BorderTopWidth()),
      NinePieceImage::ComputeOutset(outset.right, style.BorderRightWidth()),
      NinePieceImage::ComputeOutset(outset.bottom, style.BorderBottomWidth()),
      NinePieceImage::ComputeOutset(outset.left, style.BorderLeftWidth()));
}

// The rect of that clip for a box at `paint_offset`:
// CSSMaskPainter::MaskBoundingBox(). None if it has the bounds of all that is
// in the box, which cut nothing.
std::optional<gfx::RectF> MaskClip(const LayoutObject& object,
                                   const PhysicalOffset& paint_offset) {
  const ComputedStyle& style = object.Style();
  if (std::ranges::any_of(style.MaskLayers().Layers(),
                          [](const FillLayer& layer) {
                            return layer.clip == CssValueId::kNoClip;
                          })) {
    return std::nullopt;
  }

  const auto* const box = DynamicTo<LayoutBox>(object);
  PhysicalRect maximum_mask_region =
      box ? PhysicalBorderBoxRect(*box)
          : To<LayoutInline>(object).PhysicalLinesBoundingBox();
  if (style.MaskBoxImage().GetImage()) {
    maximum_mask_region.Expand(MaskBoxImageOutsets(style));
  }
  maximum_mask_region.Move(paint_offset);
  return gfx::RectF(maximum_mask_region);
}

}  // namespace

const LayoutBox* OwnerLayoutBox(const LayoutView& view) {
  const HTMLFrameOwnerElement* const owner = OwnerOf(view);
  return owner ? DynamicTo<LayoutBox>(owner->GetLayoutObject()) : nullptr;
}

bool MovesPixelsByFilter(const LayoutObject& object) {
  // NeedsFilter().
  if (object.IsSVGChild() ? object.IsText() : !HasLayer(object)) {
    return false;
  }
  const ComputedStyle& style = object.Style();
  return HasReflection(object) ||
         HasFilterEffectThatMovesPixels(object, style.Filter());
}

PaintProperties::PaintProperties() {
  TransformNode& root = transforms_.emplace_back();
  root.plane_root = &root;
  clips_.push_back({.local_transform_space = &root});
}

PaintProperties::~PaintProperties() = default;

// static
PhysicalOffset PaintProperties::PaintOffsetOf(const LayoutObject& object) {
  PaintProperties properties;
  properties.makes_clips_ = false;
  return properties.LocalBorderBox(object).paint_offset;
}

const PaintProperties::State& PaintProperties::LocalBorderBox(
    const LayoutObject& object) {
  return BoxOf(object).local_border_box;
}

const PaintProperties::State& PaintProperties::Contents(
    const LayoutObject& object) {
  return BoxOf(object).contents;
}

const PaintProperties::Nodes& PaintProperties::NodesOf(
    const LayoutObject& object) {
  return BoxOf(object).nodes;
}

bool PaintProperties::MapToVisualRectInAncestorSpace(
    const LayoutObject& object,
    const LayoutBoxModelObject& ancestor,
    gfx::RectF& rect,
    VisualRectFlags visual_rect_flags,
    InkOverflow* ink_overflow) {
  if (&object == &ancestor) {
    return true;
  }
  const Box& box = BoxOf(object);
  State local = box.local_border_box;
  if (visual_rect_flags.Has(VisualRectFlag::kIgnoreLocalClipPath) &&
      box.clip_path_clip) {
    local.clip = box.clip_path_clip->parent;
  }
  const State& contents = Contents(ancestor);
  rect.Offset(gfx::Vector2dF(local.paint_offset));
  const bool intersects =
      MapVisualRect(local, contents, rect, visual_rect_flags, ink_overflow);
  // A rect that no clip leaves anything of stays empty, wherever it is.
  rect.Offset(-gfx::Vector2dF(contents.paint_offset));
  return intersects;
}

bool PaintProperties::MapVisualRect(State local,
                                    const State& ancestor,
                                    gfx::RectF& rect,
                                    VisualRectFlags visual_rect_flags,
                                    InkOverflow* ink_overflow) const {
  // GeometryMapper::SlowLocalToAncestorVisualRectWithPixelMovingFilters().
  const ClipNode* const ancestor_filter_clip =
      ink_overflow ? NearestFilterClip(ancestor.clip) : nullptr;
  const ClipNode* filter_clip =
      ink_overflow ? NearestFilterClip(local.clip) : nullptr;
  while (filter_clip != ancestor_filter_clip) {
    if (!filter_clip) {
      // Abnormal clip hierarchy.
      rect = gfx::RectF(InfiniteIntRect());
      return true;
    }
    const State filter_state = {.transform = filter_clip->local_transform_space,
                                .clip = filter_clip};
    if (!LocalToAncestorVisualRect(local, filter_state, rect,
                                   visual_rect_flags)) {
      rect = gfx::RectF();
      return false;
    }
    // Blink starts a space at the box of a filter that goes by where it is.
    const gfx::Vector2dF offset(
        ToRoundedVector2d(filter_clip->filter_paint_offset));
    rect.Offset(-offset);
    rect = ink_overflow->MapRectInEffect(*filter_clip->filter, rect);
    rect.Offset(offset);
    local.transform = filter_state.transform;
    local.clip = filter_clip->parent;
    filter_clip = NearestFilterClip(local.clip);
  }
  return LocalToAncestorVisualRect(local, ancestor, rect, visual_rect_flags);
}

gfx::RectF PaintProperties::VisualRectIn(const LayoutView& view,
                                         const LayoutObject& object,
                                         gfx::RectF rect,
                                         InkOverflow& ink_overflow) {
  // The first may move what the second looks up.
  const State local = LocalBorderBox(object);
  const State ancestor = LocalBorderBox(view);
  return MapVisualRect(local, ancestor, rect, {}, &ink_overflow) ? rect
                                                                 : gfx::RectF();
}

std::optional<PhysicalRect> PaintProperties::ClipRectInContainer(
    const LayoutObject& object,
    const LayoutObject& container,
    InkOverflow& ink_overflow) {
  if (&object == &container) {
    return std::nullopt;
  }
  const State& local = LocalBorderBox(object);
  State ancestor = LocalBorderBox(container);
  ancestor.clip = Contents(container).clip;
  std::optional<gfx::RectF> clip_rect;
  if (const auto* const box = DynamicTo<LayoutBox>(object);
      box && box->GetOverflowClipAxes() != kNoOverflowClip) {
    clip_rect = gfx::RectF(ink_overflow.VisualOverflowRect(*box));
    clip_rect->Offset(gfx::Vector2dF(local.paint_offset));
    MapVisualRect(local, ancestor, *clip_rect, {}, &ink_overflow);
  } else {
    clip_rect = LocalToAncestorClipRect(local.clip, ancestor, {});
  }
  if (!clip_rect) {
    return std::nullopt;
  }
  PhysicalRect result = PhysicalRect::FastAndLossyFromRectF(*clip_rect);
  result.Move(-ancestor.paint_offset);
  return result;
}

gfx::Transform PaintProperties::LocalToViewTransform(
    const LayoutObject& object) {
  // SVGLayoutSupport::MapLocalToAncestor(): one in an svg goes up to its box,
  // which keeps the fraction of a pixel that what is painted in it loses.
  if (object.IsSVGChild()) {
    AffineTransform to_border_box;
    const LayoutSVGRoot& svg_root =
        svg_layout_support::ComputeTransformToSVGRoot(object, to_border_box);
    gfx::Transform transform = LocalToViewTransform(svg_root);
    transform.PreConcat(to_border_box.ToTransform());
    // LayoutSVGBlock::MapLocalToAncestor(): the coordinates of a
    // <foreignObject> are those of its border box.
    if (const auto* const foreign_object =
            DynamicTo<LayoutSVGForeignObject>(object)) {
      transform.Translate(gfx::Vector2dF(foreign_object->PhysicalLocation()));
    }
    return transform;
  }
  const State& local = LocalBorderBox(object);
  const State& view = LocalBorderBox(*object.View());
  gfx::Transform transform =
      SourceToDestinationProjection(*local.transform, *view.transform)
          .value_or(gfx::Transform());
  transform.Translate(gfx::Vector2dF(local.paint_offset));
  transform.PostTranslate(-gfx::Vector2dF(view.paint_offset));
  return transform;
}

bool PaintProperties::IsOnlyMovedOrEnlargedIn(const LayoutObject& object,
                                              const LayoutView& view) {
  const TransformNode& source = *LocalBorderBox(object).transform;
  const TransformNode& destination = *LocalBorderBox(view).transform;
  // We conservatively consider any 3D transform in the container chain to be
  // disqualifying here, even if the net transform flattens out to an acceptable
  // 2D matrix. This could be relaxed, but would require an update to
  // IsHitCandidateForDepthOrder() in the hit testing code. This must be checked
  // before SourceToDestinationProjection(), which flattens.
  if (source.plane_root != destination.plane_root) {
    return false;
  }
  return SourceToDestinationProjection(source, destination)
      .value_or(gfx::Transform())
      .Is2dProportionalUpscaleAndOr2dTranslation();
}

gfx::Transform PaintProperties::ViewToAncestorViewTransform(
    const LayoutView& view,
    const LayoutView& ancestor) {
  if (&view == &ancestor) {
    return gfx::Transform();
  }
  const LayoutBox* const owner = OwnerLayoutBox(view);
  const State& local = LocalBorderBox(*owner);
  const State& destination = LocalBorderBox(ancestor);
  gfx::Transform transform =
      SourceToDestinationProjection(*local.transform, *destination.transform)
          .value_or(gfx::Transform());
  transform.Translate(gfx::Vector2dF(local.paint_offset +
                                     PhysicalContentBoxRect(*owner).offset));
  return transform;
}

gfx::Transform PaintProperties::ReplacedContentTransform(
    const LayoutSVGRoot& svg_root) {
  return TransformToPixelSnappedBorderBox(svg_root,
                                          LocalBorderBox(svg_root).paint_offset)
      .ToTransform();
}

gfx::RectF PaintProperties::MapRect(const TransformNode& source,
                                    const TransformNode& destination,
                                    const gfx::RectF& rect) const {
  const std::optional<gfx::Transform> projection =
      SourceToDestinationProjection(source, destination);
  return projection ? projection->MapRect(rect) : rect;
}

std::optional<gfx::RectF> PaintProperties::ClipRectBelow(
    const State& local,
    const State& ancestor) const {
  return LocalToAncestorClipRect(local.clip, ancestor, {});
}

const PaintProperties::Box& PaintProperties::BoxOf(const LayoutObject& object) {
  if (const auto it = boxes_.find(&object); it != boxes_.end()) {
    return it->second;
  }
  // The boxes from `object` up to the first that is known, or to the outermost
  // view, without a call for each: a page can nest them deeper than the stack.
  HeapValueVector<cppgc::Member<const LayoutObject>> path;
  const Box* parent = nullptr;
  for (const LayoutObject* next = &object; next && !parent;) {
    path.push_back(next);
    next = next->IsLayoutView() ? OwnerLayoutBox(To<LayoutView>(*next))
                                : next->Parent();
    if (const auto it = boxes_.find(next); it != boxes_.end()) {
      parent = &it->second;
    }
  }
  for (const cppgc::Member<const LayoutObject>& member :
       std::views::reverse(path)) {
    const LayoutObject& next = *member;
    CHECK(next.IsLayoutView() || parent);
    const Context context =
        next.IsLayoutView()
            ? ContextForFrame(OwnerLayoutBox(To<LayoutView>(next)))
            : parent->context_for_children;
    parent = &boxes_.emplace(&next, MakeBox(next, context)).first->second;
  }
  return *parent;
}

PaintProperties::Context PaintProperties::ContextForFrame(
    const LayoutBox* owner) {
  Context context;
  if (owner) {
    context.current = BoxOf(*owner).context_for_children.current;
    // PrePaintTreeWalk::Walk(): subpixel accumulation doesn't propagate across
    // embedded view.
    context.current.paint_offset += PhysicalContentBoxRect(*owner).offset;
    context.current.paint_offset =
        PhysicalOffset(ToRoundedPoint(context.current.paint_offset));
  } else {
    context.current = {.transform = &root_transform(), .clip = &clips_.front()};
  }
  context.absolute_position = context.current;
  context.fixed_position = context.current;
  return context;
}

PaintProperties::Box PaintProperties::MakeBox(const LayoutObject& object,
                                              Context context) {
  State& current = context.current;
  const auto* const box = DynamicTo<LayoutBox>(object);

  // UpdatePaintOffset().
  if (object.IsBoxModelObject() && object.IsOutOfFlowPositioned()) {
    current = object.IsFixedPositioned() ? context.fixed_position
                                         : context.absolute_position;
  }
  if (box) {
    current.paint_offset += box->PhysicalLocation();
  }

  // UpdateForPaintOffsetTranslation(), UpdatePaintOffsetTranslation(),
  // UpdateStickyTranslation() and UpdateAnchorPositionScrollTranslation(). The
  // last does not round, and is no part of the paint offset. It has its space
  // before anything has scrolled too. Blink also starts a space for a scroller
  // and others, whose offset goes on as a whole, so that it changes nothing but
  // the paint offsets. Those are asked for on their own to tell when a box is
  // painted anew, and so with the spaces that come and go as something scrolls.
  // A box that is fixed to the view has its space for LayoutShifts, which
  // counts from there. That of an outermost svg must not get into the units of
  // its viewBox.
  const PhysicalOffset sticky_offset = StickyPositionOffset(object);
  const PhysicalOffset anchor_offset = AnchorPositionScrollOffset(object);
  const std::optional<gfx::Transform> layer_transform = LayerTransform(object);
  const bool isolates = NeedsIsolationNodes(object);
  const bool prevents_accumulation = PreventsSubpixelAccumulation(object);
  Nodes nodes{.isolates = isolates};
  if (object.IsLayoutView() || IsA<LayoutSVGRoot>(object) || layer_transform ||
      isolates || prevents_accumulation ||
      NeedsAnchorPositionScrollAdjustment(object) ||
      (box && (makes_clips_ ? box->IsFixedToView()
                            : StartsSpaceWhileScrolled(*box)))) {
    gfx::Vector2d translation = ToRoundedVector2d(current.paint_offset);
    nodes.paint_offset_translation = translation;
    current.paint_offset -= PhysicalOffset(translation);
    // Don't propagate subpixel accumulation through paint isolation.
    current.paint_offset = isolates || prevents_accumulation
                               ? PhysicalOffset()
                               : PropagatedSubpixelAccumulation(
                                     current.paint_offset, layer_transform);
    current.paint_offset += sticky_offset;
    const gfx::Vector2d sticky_translation =
        ToRoundedVector2d(current.paint_offset);
    current.paint_offset -= PhysicalOffset(sticky_translation);
    translation += sticky_translation;
    current.transform =
        AddTransform(current.transform,
                     gfx::Transform::MakeTranslation(
                         translation.x() + anchor_offset.left.ToFloat(),
                         translation.y() + anchor_offset.top.ToFloat()),
                     context.should_flatten_inherited_transform);
    if (object.IsLayoutView()) {
      context.fixed_position.transform = current.transform;
    }
  } else {
    current.paint_offset += sticky_offset;
  }

  // UpdateTransformForSVGChild() and UpdateTransform(), with the individual
  // transforms before it.
  const bool preserves_3d =
      HasTransformRelatedProperty(object) && object.Style().Preserves3D();
  if (object.IsSVGChild()) {
    current.transform = AddTransform(
        current.transform, object.LocalToSVGParentTransform().ToTransform(),
        context.should_flatten_inherited_transform);
    context.should_flatten_inherited_transform = true;
  } else if (layer_transform || preserves_3d) {
    current.transform = AddTransform(
        current.transform, layer_transform.value_or(gfx::Transform()),
        context.should_flatten_inherited_transform);
    context.should_flatten_inherited_transform = !preserves_3d;
  } else if (!object.IsAnonymous()) {
    // 3D rendering contexts follow the DOM ancestor chain, so flattening should
    // apply regardless of presence of transform.
    context.should_flatten_inherited_transform = true;
  }

  Box result;

  // A clip that holds for all that is in the box, wherever it is positioned.
  const auto clip_everything = [&](const gfx::RectF& rect) {
    const ClipNode* const clip = AddClip(current, rect);
    current.clip = clip;
    context.absolute_position.clip = clip;
    context.fixed_position.clip = clip;
    return clip;
  };

  // UpdateClipPathClip().
  if (std::optional<gfx::RectF> clip_path =
          makes_clips_ ? LocalClipPathBoundingBox(object) : std::nullopt) {
    // What is in an svg has no paint offset, but that of a foreignObject can
    // still be there, as it contains the `x` and `y` of the geometry.
    if (!object.IsSVGChild()) {
      clip_path->Offset(gfx::Vector2dF(current.paint_offset));
    }
    result.clip_path_clip = clip_everything(*clip_path);
  }

  // UpdateEffect().
  if (makes_clips_ && HasMaskClip(object)) {
    if (const std::optional<gfx::RectF> mask =
            MaskClip(object, current.paint_offset)) {
      clip_everything(*mask);
    } else {
      // It still is below the clips around the box.
      context.absolute_position.clip = current.clip;
      context.fixed_position.clip = current.clip;
    }
  }

  // UpdateCssClip().
  const ClipNode* css_clip = nullptr;
  if (makes_clips_ && box && HasCSSClip(object)) {
    PhysicalRect clip_rect = CSSClipRect(*box);
    clip_rect.Move(current.paint_offset);
    css_clip = AddClip(current, gfx::RectF(clip_rect));
    current.clip = css_clip;
  }

  // UpdateFilter(). A filter contains all that is in its box.
  if (makes_clips_ && MovesPixelsByFilter(object)) {
    clips_.push_back({.parent = current.clip,
                      .local_transform_space = current.transform,
                      .filter = &object,
                      .filter_paint_offset = current.paint_offset});
    current.clip = &clips_.back();
  }

  result.local_border_box = current;

  // UpdateOverflowClip().
  if (const std::optional<gfx::RectF> clip_rect =
          makes_clips_ ? OverflowClip(object, current.paint_offset)
                       : std::nullopt) {
    current.clip = AddClip(current, *clip_rect);
    nodes.clips_overflow = true;
  }
  result.nodes = nodes;

  // UpdatePerspective().
  if (box && HasPerspective(object)) {
    const gfx::PointF origin =
        PerspectiveOrigin(*box) + gfx::Vector2dF(current.paint_offset);
    gfx::Transform perspective;
    perspective.ApplyPerspectiveDepth(object.Style().UsedPerspective());
    perspective.ApplyTransformOrigin(origin.x(), origin.y(), 0);
    current.transform =
        AddTransform(current.transform, perspective,
                     context.should_flatten_inherited_transform);
    context.should_flatten_inherited_transform = false;
  }

  // UpdateReplacedContentTransform(). SVG painters don't use paint offset: it
  // is baked into the transform node instead.
  if (const auto* const svg_root = DynamicTo<LayoutSVGRoot>(object)) {
    current.transform = AddTransform(
        current.transform,
        TransformToPixelSnappedBorderBox(*svg_root, current.paint_offset)
            .ToTransform(),
        context.should_flatten_inherited_transform);
    context.should_flatten_inherited_transform = true;
    current.paint_offset = PhysicalOffset();
  }

  // UpdateScrollAndScrollTranslation().
  if (box && box->IsScrollContainer()) {
    const PhysicalOffset scroll_offset = ScrolledContentOffset(*box);
    if (!scroll_offset.IsZero()) {
      current.transform = AddTransform(
          current.transform,
          gfx::Transform::MakeTranslation(-gfx::Vector2dF(scroll_offset)),
          context.should_flatten_inherited_transform);
    }
  }

  result.contents = {.transform = current.transform,
                     .clip = current.clip,
                     .paint_offset = result.local_border_box.paint_offset};

  // UpdateOutOfFlowContext().
  if (object.IsBoxModelObject()) {
    if (object.CanContainAbsolutePositionObjects()) {
      context.absolute_position = current;
    }
    if (object.IsLayoutView()) {
      // Fixed position transform should not be affected.
      const TransformNode* const fixed_transform =
          context.fixed_position.transform;
      context.fixed_position = current;
      context.fixed_position.transform = fixed_transform;
    } else if (object.CanContainFixedPositionObjects()) {
      context.fixed_position = current;
    } else if (css_clip) {
      // CSS clip applies to all descendants, even if this object is not a
      // containing block ancestor of the descendant. It is okay for
      // absolute-position descendants because having CSS clip implies being
      // absolute position container. However for fixed-position descendants we
      // need to insert the clip here if we are not a containing block ancestor
      // of them.
      if (context.fixed_position.clip == css_clip->parent) {
        context.fixed_position.clip = css_clip;
      } else {
        clips_.push_back(*css_clip);
        clips_.back().parent = context.fixed_position.clip;
        context.fixed_position.clip = &clips_.back();
      }
    }
  }

  result.context_for_children = context;
  return result;
}

const PaintProperties::TransformNode* PaintProperties::AddTransform(
    const TransformNode* parent,
    const gfx::Transform& matrix,
    bool flattens_inherited_transform) {
  TransformNode& node = transforms_.emplace_back();
  node.parent = parent;
  node.matrix = matrix;
  node.flattens_inherited_transform = flattens_inherited_transform;

  // GeometryMapperTransformCache::Update().
  gfx::Transform inverse;
  if (!matrix.IsFlat() || !matrix.GetInverse(&inverse)) {
    node.plane_root = &node;
  } else {
    node.plane_root = parent->plane_root;
    node.to_plane_root = parent->to_plane_root * matrix;
    node.from_plane_root = inverse * parent->from_plane_root;
  }
  if (node.plane_root != &root_transform()) {
    // It goes by the parent's, which so is there, however deep the node is.
    ScreenTransformOf(node);
  }
  return &node;
}

const PaintProperties::ClipNode* PaintProperties::AddClip(
    const State& state,
    const gfx::RectF& rect) {
  clips_.push_back({.parent = state.clip,
                    .local_transform_space = state.transform,
                    .rect = rect});
  return &clips_.back();
}

// static
const PaintProperties::ClipNode* PaintProperties::NearestFilterClip(
    const ClipNode* clip) {
  while (clip && !clip->filter) {
    clip = clip->parent;
  }
  return clip;
}

const PaintProperties::TransformNode::ScreenTransform&
PaintProperties::ScreenTransformOf(const TransformNode& node) const {
  if (node.screen_transform) {
    return *node.screen_transform;
  }
  TransformNode::ScreenTransform screen_transform;
  if (node.plane_root == &root_transform()) {
    screen_transform = {.to_screen = node.to_plane_root,
                        .projection_from_screen = node.from_plane_root};
  } else {
    gfx::Transform& to_screen = screen_transform.to_screen;
    to_screen = ScreenTransformOf(*node.parent).to_screen;
    if (node.flattens_inherited_transform) {
      to_screen.Flatten();
    }
    to_screen.PreConcat(node.matrix);
    gfx::Transform flattened = to_screen;
    flattened.Flatten();
    gfx::Transform projection;
    if (flattened.GetInverse(&projection)) {
      screen_transform.projection_from_screen = projection;
    }
  }
  return node.screen_transform.emplace(screen_transform);
}

std::optional<gfx::Transform> PaintProperties::SourceToDestinationProjection(
    const TransformNode& source,
    const TransformNode& destination) const {
  if (&source == &destination) {
    return gfx::Transform();
  }

  // Case 1: Check if source and destination are known to be coplanar.
  // Even if destination may have invertible screen projection,
  // this formula is likely to be numerically more stable.
  if (source.plane_root == destination.plane_root) {
    return destination.from_plane_root * source.to_plane_root;
  }

  // Case 2: Check if we can fallback to the canonical definition of
  // flatten(destination_to_screen)^-1 * flatten(source_to_screen)
  // If flatten(destination_to_screen)^-1 is invalid, we are out of luck.
  const std::optional<gfx::Transform>& projection =
      ScreenTransformOf(destination).projection_from_screen;
  if (!projection) {
    return std::nullopt;
  }

  // Case 3: Compute:
  // flatten(destination_to_screen)^-1 * flatten(source_to_screen)
  gfx::Transform matrix = *projection * ScreenTransformOf(source).to_screen;
  matrix.Flatten();
  return matrix;
}

std::optional<gfx::RectF> PaintProperties::LocalToAncestorClipRect(
    const ClipNode* descendant_clip,
    const State& ancestor,
    VisualRectFlags visual_rect_flags) const {
  std::vector<const ClipNode*> intermediate_nodes;
  const ClipNode* node = descendant_clip;
  for (; node && node != ancestor.clip; node = node->parent) {
    if (!node->filter) {
      intermediate_nodes.push_back(node);
    }
  }
  if (!node) {
    // Don't clip if the clip tree has abnormal hierarchy.
    return std::nullopt;
  }

  std::optional<gfx::RectF> clip;
  for (const ClipNode* const each : std::views::reverse(intermediate_nodes)) {
    const std::optional<gfx::Transform> projection =
        SourceToDestinationProjection(*each->local_transform_space,
                                      *ancestor.transform);
    if (!projection) {
      return gfx::RectF();
    }
    const gfx::RectF mapped_rect = projection->MapRect(each->rect);
    if (!clip) {
      clip = mapped_rect;
    } else if (visual_rect_flags.Has(VisualRectFlag::kEdgeInclusive)) {
      clip->InclusiveIntersect(mapped_rect);
    } else {
      clip->Intersect(mapped_rect);
    }
  }
  return clip;
}

bool PaintProperties::LocalToAncestorVisualRect(
    const State& local,
    const State& ancestor,
    gfx::RectF& rect,
    VisualRectFlags visual_rect_flags) const {
  if (local.transform == ancestor.transform && local.clip == ancestor.clip) {
    return true;
  }

  const std::optional<gfx::Transform> projection =
      SourceToDestinationProjection(*local.transform, *ancestor.transform);
  if (!projection) {
    // A failure implies either source-to-plane or destination-to-plane being
    // singular. Either way, the element won't be renderable thus returning
    // empty rect.
    rect = gfx::RectF();
    return false;
  }
  rect = projection->MapRect(rect);

  if (visual_rect_flags.Has(VisualRectFlag::kSkipAncestorAndViewportClips)) {
    return true;
  }

  const std::optional<gfx::RectF> clip_rect =
      LocalToAncestorClipRect(local.clip, ancestor, visual_rect_flags);
  if (visual_rect_flags.Has(VisualRectFlag::kEdgeInclusive)) {
    return !clip_rect || rect.InclusiveIntersect(*clip_rect);
  }
  if (clip_rect) {
    rect.Intersect(*clip_rect);
  }
  return !rect.IsEmpty();
}

}  // namespace mitto
