// Copyright 2014 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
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
// Upstream: third_party/blink/renderer/platform/graphics/paint/cull_rect.cc
// Upstream: third_party/blink/renderer/core/paint/cull_rect_updater.cc
// Upstream: third_party/blink/renderer/core/paint/compositing/compositing_reason_finder.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc

#include "mitto/layout/cull_rects.h"

#include <algorithm>
#include <ranges>

#include "base/check.h"
#include "mitto/css/css_property_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/outsets.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace {

constexpr int kReasonablePixelLimit = LayoutUnit::kIntMax;

// This is the size, in css pixels, for which we start using the minimum
// expansion rect.
constexpr int kSmallScrollerArea = 100000;

// features::kCullRectPixelDistanceToExpand and kCullRectChangedEnoughDistance.
constexpr int kPixelDistanceToExpand = 4000;
constexpr int kChangedEnoughDistance = 512;

float ExpansionRatio(const LayoutView& root) {
  const Window* const window = root.GetDocument().DefaultView();
  return window ? window->LayoutZoomFactor() : 1;
}

// The nearest box around `object`, in whose coordinates it is, that has a
// layer, through the frame of its document. Null for that of the page.
const LayoutObject* ContainerWithLayer(const LayoutObject& object) {
  const LayoutObject* container = &object;
  do {
    container = container->IsLayoutView()
                    ? OwnerLayoutBox(To<LayoutView>(*container))
                    : container->Container();
  } while (container && !HasLayer(*container));
  return container;
}

// CompositingReasonCombos::kRequiresCullRectExpansion: what can move `object`
// without a new paint.
bool RequiresExpansion(const LayoutObject& object) {
  const ComputedStyle& style = object.Style();
  if (object.IsStickyPositioned()) {
    return true;
  }
  return object.IsBox() &&
         (style.Has3DTransformOperation() ||
          style.HasWillChangeAnyTransformProperty() ||
          style.HasWillChangeProperty(CssPropertyId::kPerspective) ||
          style.HasWillChangeProperty(CssPropertyId::kTransformStyle));
}

// PaintLayerScrollableArea::PrefersNonCompositedScrolling().
bool PrefersNonCompositedScrolling(const LayoutBox& scroller) {
  Node* const node = scroller.GetNode();
  const Element* const element = scroller.GetElement();
  const Element* const text_control = node ? EnclosingTextControl(node) : nullptr;
  return (element && element->HasHTMLTagName(u"select")) ||
         (text_control && text_control->HasHTMLTagName(u"input"));
}

}  // namespace

CullRects::CullRects(const LayoutView& root, PaintProperties& paint_properties)
    : root_(root),
      paint_properties_(paint_properties),
      expansion_ratio_(ExpansionRatio(root)) {}

CullRects::~CullRects() = default;

bool CullRects::MayPaint(const LayoutObject& object, const PhysicalRect& rect) {
  if (HasLayer(object)) {
    const PaintProperties::State& state =
        paint_properties_->LocalBorderBox(object);
    return Intersects(LayerOf(object).self, state, state, rect);
  }
  const LayoutObject* const container = ContainerWithLayer(object);
  CHECK(container);
  return Intersects(LayerOf(*container).contents,
                    paint_properties_->Contents(*container),
                    paint_properties_->LocalBorderBox(object), rect);
}

bool CullRects::MayPaintIn(const LayoutObject& container,
                           const PhysicalRect& rect) {
  const LayoutObject* const layer_object =
      HasLayer(container) ? &container : ContainerWithLayer(container);
  CHECK(layer_object);
  return Intersects(LayerOf(*layer_object).contents,
                    paint_properties_->Contents(*layer_object),
                    paint_properties_->Contents(container), rect);
}

bool CullRects::Intersects(const CullRect& cull_rect,
                           const PaintProperties::State& of_cull_rect,
                           const PaintProperties::State& of_rect,
                           const PhysicalRect& rect) const {
  if (rect.IsEmpty()) {
    return false;
  }
  if (!cull_rect) {
    return true;
  }
  PhysicalRect moved = rect;
  moved.Move(of_rect.paint_offset);
  // What is in an svg can have a transform of its own without a layer.
  return paint_properties_
      ->MapRect(*of_rect.transform, *of_cull_rect.transform, gfx::RectF(moved))
      .Intersects(gfx::RectF(*cull_rect));
}

const CullRects::Layer& CullRects::LayerOf(const LayoutObject& object) {
  if (const auto it = layers_.find(&object); it != layers_.end()) {
    return it->second;
  }
  // As in PaintProperties::BoxOf(), without a call for each.
  HeapValueVector<cppgc::Member<const LayoutObject>> path;
  const LayoutObject* parent_object = &object;
  while (parent_object != &*root_ && !layers_.contains(parent_object)) {
    path.push_back(parent_object);
    parent_object = ContainerWithLayer(*parent_object);
    CHECK(parent_object);
  }
  auto parent = layers_.find(parent_object);
  if (parent == layers_.end()) {
    Layer root;
    ApplyScroll(*root_, root.contents);
    parent = layers_.emplace(&*root_, root).first;
  }
  for (const cppgc::Member<const LayoutObject>& member :
       std::views::reverse(path)) {
    const Layer layer = MakeLayer(*member, *parent_object, parent->second);
    parent = layers_.emplace(member.Get(), layer).first;
    parent_object = member.Get();
  }
  return parent->second;
}

CullRects::Layer CullRects::MakeLayer(const LayoutObject& object,
                                      const LayoutObject& parent_object,
                                      const Layer& parent) {
  Layer layer;
  const ComputedStyle& style = object.Style();
  // ShouldUseInfiniteCullRect(). Cull rect mapping doesn't work under
  // perspective in some cases.
  const std::optional<gfx::Transform> transform = LayerTransform(object);
  layer.subtree_is_infinite = parent.subtree_is_infinite ||
                              HasPerspective(object) ||
                              (transform && transform->HasPerspective());
  if (layer.subtree_is_infinite || MovesPixelsByFilter(object) ||
      style.HasCurrentTransformRelatedAnimation()) {
    return layer;
  }

  // ComputeFragmentCullRect().
  PaintProperties::State state = paint_properties_->LocalBorderBox(object);
  if (object.IsFixedPositioned() && parent_object.IsLayoutView()) {
    // Use the viewport clip and ignore additional clips (e.g. clip-paths)
    // because they are applied on this fixed-position layer by non-containers
    // which may change location relative to this layer on viewport scroll.
    state.clip = paint_properties_->Contents(parent_object).clip;
    layer.self = parent.self;
    ApplyPaintProperties(paint_properties_->LocalBorderBox(parent_object),
                         state, layer.self);
  } else {
    layer.self = parent.contents;
    ApplyPaintProperties(paint_properties_->Contents(parent_object), state,
                         layer.self);
  }
  if (layer.self && !layer.self->IsEmpty() && RequiresExpansion(object)) {
    // Direct compositing reasons such as will-change transform can cause the
    // content to move arbitrarily, so there is no exact cull rect. To avoid
    // extreme expansion in the presence of nested composited transforms, the
    // heuristic is skipped for rects that are already very large.
    const int distance = DistanceToExpand(*state.transform);
    if (layer.self->width() < distance) {
      layer.self->Outset(gfx::Outsets::VH(0, distance));
    }
    if (layer.self->height() < distance) {
      layer.self->Outset(gfx::Outsets::VH(distance, 0));
    }
  }

  // ComputeFragmentContentsCullRect().
  layer.contents = layer.self;
  if (const auto* const box = DynamicTo<LayoutBox>(object);
      box && box->IsScrollContainer()) {
    ApplyScroll(*box, layer.contents);
  } else {
    ApplyPaintProperties(paint_properties_->LocalBorderBox(object),
                         paint_properties_->Contents(object), layer.contents);
  }
  return layer;
}

bool CullRects::ApplyPaintProperties(const PaintProperties::State& source,
                                     const PaintProperties::State& destination,
                                     CullRect& cull_rect) const {
  const std::optional<gfx::RectF> clip =
      paint_properties_->ClipRectBelow(destination, source);
  if (clip) {
    gfx::Rect clip_rect = gfx::ToEnclosingRect(*clip);
    if (cull_rect) {
      clip_rect.Intersect(*cull_rect);
    }
    cull_rect = clip_rect;
    if (clip_rect.IsEmpty()) {
      return false;
    }
  }
  if (cull_rect) {
    *cull_rect = gfx::ToEnclosingRect(paint_properties_->MapRect(
        *source.transform, *destination.transform, gfx::RectF(*cull_rect)));
    // The mapping can produce extremely large numbers.
    cull_rect->Intersect(
        gfx::Rect(-kReasonablePixelLimit, -kReasonablePixelLimit,
                  2 * kReasonablePixelLimit, 2 * kReasonablePixelLimit));
  }
  return true;
}

void CullRects::ApplyScroll(const LayoutBox& scroller, CullRect& cull_rect) {
  const PaintProperties::State& self =
      paint_properties_->LocalBorderBox(scroller);
  const PaintProperties::State& contents =
      paint_properties_->Contents(scroller);
  if (!ApplyPaintProperties(self,
                            {.transform = self.transform,
                             .clip = contents.clip,
                             .paint_offset = self.paint_offset},
                            cull_rect) ||
      !cull_rect) {
    return;
  }

  PhysicalRect clip_rect = OverflowClipRect(scroller);
  clip_rect.Move(self.paint_offset);
  const gfx::Rect container_rect = ToPixelSnappedRect(clip_rect);
  PhysicalRect overflow_rect = ScrollContainerOverflowRect(scroller);
  overflow_rect.Move(self.paint_offset);
  gfx::Rect contents_rect = ToPixelSnappedRect(overflow_rect);
  contents_rect.Union(container_rect);

  // CullRect::CanExpandForScroll(), of a box with a scroll node. One whose only
  // overflow is hidden has none until it has scrolled.
  const ComputedStyle& style = scroller.Style();
  const int scroll_range_x = contents_rect.width() - container_rect.width();
  const int scroll_range_y = contents_rect.height() - container_rect.height();
  const bool scrolls_x = scroll_range_x > 0 && style.ScrollsOverflowX();
  const bool scrolls_y = scroll_range_y > 0 && style.ScrollsOverflowY();
  const ScrollableArea* const area = scroller.GetScrollableArea();
  const bool can_expand =
      !PrefersNonCompositedScrolling(scroller) &&
      (scrolls_x || scrolls_y ||
       ((style.ScrollsOverflowX() || style.ScrollsOverflowY()) &&
        (scroll_range_x > 0 || scroll_range_y > 0) && area &&
        area->HasScrollNode()));
  if (can_expand) {
    // Always start from the container rect, i.e. ignore ancestor clips.
    cull_rect =
        cull_rect->Intersects(container_rect) ? container_rect : gfx::Rect();
  } else {
    cull_rect->Intersect(container_rect);
  }
  if (cull_rect->IsEmpty()) {
    return;
  }
  *cull_rect = gfx::ToEnclosingRect(paint_properties_->MapRect(
      *self.transform, *contents.transform, gfx::RectF(*cull_rect)));
  if (!can_expand) {
    return;
  }

  // The small scroller optimization doesn't apply to the root scroller.
  const bool is_small_scroller =
      ContainerWithLayer(scroller) &&
      container_rect.size().Area64() <=
          kSmallScrollerArea * expansion_ratio_ * expansion_ratio_;
  const int min_expansion = MinimumDistanceToExpand();
  int outset_x =
      is_small_scroller ? min_expansion : DistanceToExpand(*contents.transform);
  int outset_y = outset_x;
  if (scroll_range_x <= 0) {
    outset_x = 0;
  }
  if (scroll_range_y <= 0) {
    outset_y = 0;
  }
  if (outset_x > 0 && outset_y > 0) {
    // If scroller is scrollable in both axes, expand by half to prevent the
    // area of the cull rect from being too big.
    outset_x /= 2;
    outset_y /= 2;
    // Give the extra outset beyond scroll range in one axis to the other.
    if (outset_x > scroll_range_x) {
      outset_y += outset_x - scroll_range_x;
    }
    if (outset_y > scroll_range_y) {
      outset_x += outset_y - scroll_range_y;
    }
  }
  // The operations above may have caused the outsets to exceed the scroll
  // range. Trim them back here.
  outset_x = std::min(std::max(outset_x, min_expansion), scroll_range_x);
  outset_y = std::min(std::max(outset_y, min_expansion), scroll_range_y);
  cull_rect->Outset(gfx::Outsets::VH(outset_y, outset_x));
  cull_rect->Intersect(contents_rect);
}

int CullRects::MinimumDistanceToExpand() const {
  return 2 * static_cast<int>(kChangedEnoughDistance * expansion_ratio_);
}

int CullRects::DistanceToExpand(
    const PaintProperties::TransformNode& transform) const {
  const int distance = kPixelDistanceToExpand * expansion_ratio_;
  const int min_expansion = MinimumDistanceToExpand();
  if (distance == 0) {
    // This can happen when the expansion ratio is very small.
    return min_expansion;
  }
  // GeometryMapper::SourceToDestinationApproximateMinimumScale().
  const gfx::RectF unit = paint_properties_->MapRect(
      *paint_properties_->LocalBorderBox(*root_).transform, transform,
      gfx::RectF(0, 0, 1, 1));
  const float scale = std::min(unit.width(), unit.height());
  // A very big scale may be caused by non-invertable near non-invertable
  // transforms. Fallback to scale 1. The limit is heuristic.
  if (scale > kReasonablePixelLimit / distance) {
    return distance;
  }
  return std::max(static_cast<int>(scale * distance), min_expansion);
}

}  // namespace mitto
