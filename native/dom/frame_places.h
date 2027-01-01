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
//
// Where in the page the frames of other processes are, as an
// IntersectionObserver without a root in one goes by it.
//
// Upstream: third_party/blink/renderer/core/frame/frame_view.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc

#ifndef MITTO_DOM_FRAME_PLACES_H_
#define MITTO_DOM_FRAME_PLACES_H_

#include <optional>
#include <unordered_map>

#include "base/memory/raw_ref.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class InkOverflow;
class LayoutObject;
class LayoutView;
class PaintProperties;

// Chrome's renderer knows only the frames of its own process. The parent tells
// a frame of another one how much of it shows, in whole pixels, which its
// observers then go by: less exact than what the frames of one process know.
//
// In Chrome that takes a frame of the page or more to arrive. Here a frame
// knows its place as soon as its observers ask, and it is worked out for those
// alone.
class FramePlaces {
  CPPGC_STACK_ALLOCATED();

 public:
  // mojom::blink::ViewportIntersectionState.
  struct Place {
    // What of the frame shows, in its own coordinates, and what would if the
    // viewport of the page cut nothing.
    gfx::Rect viewport_intersection;
    gfx::Rect main_frame_intersection;
    // To the coordinates of the page's document, by whole pixels.
    gfx::Transform main_frame_transform;
  };

  FramePlaces(InkOverflow& ink_overflow, PaintProperties& paint_properties);
  FramePlaces(const FramePlaces&) = delete;
  FramePlaces& operator=(const FramePlaces&) = delete;
  ~FramePlaces();

  // The view of LocalFrame::LocalFrameRoot(): that of the topmost of the frames
  // around `object` that are all in its process. Null if one of the frames
  // between has no box.
  static const LayoutView* LocalRootView(const LayoutObject& object);

  // Of the frame of `view`, a LocalRootView(), or null for the page's own.
  const Place* PlaceOf(const LayoutView& view);
  // Whether nothing in the frames around that of `view`, a LocalRootView(),
  // covers or distorts it: LocalFrame::GetOcclusionState(), which is unknown in
  // Chrome while nothing in the frame asks.
  bool IsGuaranteedNotOccluded(const LayoutView& view);

  // What the frames of the page are laid out with. Neither is worked out before
  // someone asks it.
  InkOverflow& GetInkOverflow() const { return *ink_overflow_; }
  PaintProperties& GetPaintProperties() const { return *paint_properties_; }

 private:
  // FrameView::UpdateViewportIntersection().
  Place ComputePlace(const LayoutView& view);

  const raw_ref<InkOverflow> ink_overflow_;
  const raw_ref<PaintProperties> paint_properties_;
  CPPGC_PLUGIN_IGNORE("The documents hold the views.")
  std::unordered_map<const LayoutView*, Place> places_;
  CPPGC_PLUGIN_IGNORE("The documents hold the views.")
  std::unordered_map<const LayoutView*, bool> not_occluded_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_PLACES_H_
