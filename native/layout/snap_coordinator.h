// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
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
// Finds the snap areas and the scroll-initial-target of each scroll container
// after a layout. Blink's fragments carry them up to their container as they
// are built. Here one walk of the boxes finds them, which only a document whose
// CSS names the properties has.
//
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/layout/fragment_builder.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/snap_coordinator.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/snap_coordinator.h
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc

#ifndef MITTO_LAYOUT_SNAP_COORDINATOR_H_
#define MITTO_LAYOUT_SNAP_COORDINATOR_H_

namespace mitto {

class LayoutBox;
class LayoutObject;
class LayoutView;

namespace snap_coordinator {

// Whether a box in the tree of `view` has a `scroll-snap-type` or a
// `scroll-initial-target`, by which a layout may scroll something, or had a
// `scroll-snap-type` at the last layout, which the next one tells the page of.
bool HasScrollSnapping(const LayoutView& view);

// PaintLayerScrollableArea::GetScrollInitialTarget(): the first box that
// `container` scrolls with a `scroll-initial-target`, or null.
const LayoutObject* FindScrollInitialTarget(const LayoutBox& container);

// PaintLayerScrollableArea::ApplyScrollStart(), at the end of each layout of
// `container`, before the boxes around it have theirs: one that nothing has
// scrolled yet starts at the first `scroll-initial-target` in it. Its `scroll`
// event is queued by that, so those of several come in the order in which they
// move.
void ApplyScrollInitialTarget(LayoutBox& container);

// LocalFrameView::ExecutePendingSnapUpdates(): each scroll container with
// `scroll-snap-type` learns where its areas are, and snaps if any of them or
// the container itself is another than before.
void UpdateSnapContainers(LayoutView& view);

}  // namespace snap_coordinator

}  // namespace mitto

#endif  // MITTO_LAYOUT_SNAP_COORDINATOR_H_
