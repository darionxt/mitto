// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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

#include "mitto/dom/frame_places.h"

#include <limits>
#include <vector>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/intersection_geometry.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_properties.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

// Whether `view` is of a document whose frame is the page's own.
bool IsOutermost(const LayoutView& view) {
  const Frame* const frame = view.GetDocument().GetFrame();
  return !frame || !frame->Parent();
}

// `rect`, of the document around a frame, as whole pixels of what the frame
// shows, whose size is `content_size`.
gfx::Rect ToFrame(const gfx::Transform& document_to_frame,
                  const gfx::RectF& rect,
                  const PhysicalSize& content_size) {
  const PhysicalRect mapped = PhysicalRect::EnclosingRect(
      document_to_frame.ProjectQuad(gfx::QuadF(rect)).BoundingBox());
  // Don't let ToEnclosingRect() turn an empty rect into a non-empty one.
  gfx::Rect result = mapped.IsEmpty()
                         ? gfx::Rect(ToFlooredPoint(mapped.offset), gfx::Size())
                         : ToEnclosingRect(mapped);
  // Because the geometry code uses enclosing rects, we may end up with an
  // intersection rect that is bigger than the rect we started with. Clamp the
  // size of the viewport intersection to the bounds of the iframe's content
  // rect.
  gfx::Point origin = result.origin();
  origin.SetToMax(gfx::Point());
  gfx::Size size = result.size();
  size.SetToMin(ToRoundedSize(content_size));
  return gfx::Rect(origin, size);
}

// That of the frame of `view` in the page's viewport.
IntersectionGeometry GeometryOfFrame(const LayoutView& view,
                                     bool computes_visibility,
                                     FramePlaces& places) {
  IntersectionGeometry::Flags flags = {
      IntersectionGeometry::Flag::kForFrameViewportIntersection};
  if (computes_visibility) {
    flags.Put(IntersectionGeometry::Flag::kShouldComputeVisibility);
  }
  std::optional<IntersectionGeometry::RootGeometry> root_geometry;
  // IntersectionObserver::kMinimumThreshold.
  return IntersectionGeometry(
      /*root=*/nullptr, *view.GetDocument().GetFrame()->Owner(),
      /*root_margin=*/{}, {std::numeric_limits<float>::min()},
      /*target_margin=*/{}, /*scroll_margin=*/{}, flags, root_geometry, places);
}

}  // namespace

FramePlaces::FramePlaces(InkOverflow& ink_overflow,
                         PaintProperties& paint_properties)
    : ink_overflow_(ink_overflow), paint_properties_(paint_properties) {}

FramePlaces::~FramePlaces() = default;

// static
const LayoutView* FramePlaces::LocalRootView(const LayoutObject& object) {
  const LayoutView* view = object.View();
  while (view) {
    Frame* const frame = view->GetDocument().GetFrame();
    if (!frame || &event_handling_util::LocalRootOf(*frame) == frame) {
      return view;
    }
    const LayoutBox* const owner = OwnerLayoutBox(*view);
    view = owner ? owner->View() : nullptr;
  }
  return nullptr;
}

const FramePlaces::Place* FramePlaces::PlaceOf(const LayoutView& view) {
  DCHECK_EQ(LocalRootView(view), &view);
  if (IsOutermost(view)) {
    return nullptr;
  }
  const auto found = places_.find(&view);
  if (found != places_.end()) {
    return &found->second;
  }
  const Place place = ComputePlace(view);
  return &places_.emplace(&view, place).first->second;
}

bool FramePlaces::IsGuaranteedNotOccluded(const LayoutView& view) {
  DCHECK_EQ(LocalRootView(view), &view);
  if (IsOutermost(view)) {
    return true;
  }
  const auto found = not_occluded_.find(&view);
  if (found != not_occluded_.end()) {
    return found->second;
  }
  const LayoutBox* const owner = OwnerLayoutBox(view);
  // The geometry asks for the frame around first.
  const bool is_not_occluded =
      owner && !PhysicalContentBoxRect(*owner).IsEmpty() &&
      GeometryOfFrame(view, /*computes_visibility=*/true, *this).IsVisible();
  not_occluded_.emplace(&view, is_not_occluded);
  return is_not_occluded;
}

FramePlaces::Place FramePlaces::ComputePlace(const LayoutView& view) {
  const LayoutBox* const owner = OwnerLayoutBox(view);
  if (!owner || PhysicalContentBoxRect(*owner).IsEmpty()) {
    // The frame, or an ancestor frame, is detached from layout, not visible, or
    // zero size.
    return {};
  }
  const LayoutView* const root_view = LocalRootView(*owner);
  if (!root_view) {
    return {};
  }

  Place place;
  const PhysicalRect content_rect = PhysicalContentBoxRect(*owner);
  gfx::Transform frame_to_document =
      paint_properties_->LocalToViewTransform(*owner);
  frame_to_document.Translate(gfx::Vector2dF(content_rect.offset));
  const gfx::Transform document_to_frame =
      frame_to_document.InverseOrIdentity();
  const IntersectionGeometry geometry =
      GeometryOfFrame(view, /*computes_visibility=*/false, *this);
  if (geometry.IsIntersecting()) {
    place.viewport_intersection = ToFrame(
        document_to_frame, geometry.IntersectionRect(), content_rect.size);
  }
  if (!geometry.UnclippedIntersectionRect().IsEmpty()) {
    place.main_frame_intersection =
        ToFrame(document_to_frame, geometry.UnclippedIntersectionRect(),
                content_rect.size);
  }

  place.main_frame_transform =
      paint_properties_->ViewToAncestorViewTransform(view, *root_view);
  if (const Place* const place_of_root = PlaceOf(*root_view)) {
    place.main_frame_transform.PostConcat(place_of_root->main_frame_transform);
  } else {
    // From the corner of the page's document, wherever that has scrolled to.
    place.main_frame_transform.PostTranslate(
        gfx::Vector2dF(ScrolledContentOffset(*root_view)));
  }
  // An iframe's content is always pixel-snapped, even if the iframe element has
  // non-pixel-aligned location.
  place.main_frame_transform.Round2dTranslationComponents();
  return place;
}

}  // namespace mitto
