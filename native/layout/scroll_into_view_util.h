// Copyright 2013 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Scrolling something into view: every box around it that scrolls, and the
// viewports of the frames that its own is in, each as far as the alignments
// ask for.
//
// What Blink does here for scroll markers, for a text field that opens a touch
// keyboard, for a pinch zoom and out of a fenced frame, none of which a Page
// has, is left out.
//
// Upstream: content/browser/renderer_host/render_frame_host_impl.cc
// Upstream: third_party/blink/renderer/core/frame/remote_frame.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_alignment.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_into_view_util.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_into_view_util.h

#ifndef MITTO_LAYOUT_SCROLL_INTO_VIEW_UTIL_H_
#define MITTO_LAYOUT_SCROLL_INTO_VIEW_UTIL_H_

#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class ComputedStyle;
class LayoutObject;
class ScrollPromiseResolver;

// Where a scroller puts a rect along one axis, by how much of it shows now.
struct ScrollAlignment {
  enum class Behavior {
    kNoScroll,
    kCenter,
    // Blink's kLeft and kTop, by the axis.
    kStart,
    // Its kRight and kBottom.
    kEnd,
    kClosestEdge,
  };

  static constexpr ScrollAlignment CenterIfNeeded() {
    return {Behavior::kNoScroll, Behavior::kCenter, Behavior::kClosestEdge};
  }
  static constexpr ScrollAlignment ToEdgeIfNeeded() {
    return {Behavior::kNoScroll, Behavior::kClosestEdge,
            Behavior::kClosestEdge};
  }
  // CenterAlways(), TopAlways() and their like.
  static constexpr ScrollAlignment Always(Behavior behavior) {
    return {behavior, behavior, behavior};
  }

  Behavior rect_visible;
  Behavior rect_hidden;
  Behavior rect_partial;
};

struct ScrollIntoViewParams {
  ScrollAlignment align_x = ScrollAlignment::CenterIfNeeded();
  ScrollAlignment align_y = ScrollAlignment::CenterIfNeeded();
  ScrollBehavior behavior = ScrollBehavior::kAuto;
  // Whether the box to show scrolls too, if it can.
  bool include_self = true;
  // Whether nothing but the nearest scroller around the box scrolls, which is
  // what an element as Blink's `container` comes to. That of a document element
  // is its viewport, and a frame around it in another process scrolls, too.
  bool only_nearest_container = false;
  // Whether a frame scrolls whose origin has no access to that of the frame in
  // it.
  bool cross_origin_boundaries = true;
};

namespace scroll_into_view_util {

// V8ScrollLogicalPosition without `auto`.
enum class LogicalPosition { kStart, kCenter, kEnd, kNearest };

ScrollAlignment ResolveToPhysicalAlignment(LogicalPosition inline_position,
                                           LogicalPosition block_position,
                                           PhysicalAxis axis,
                                           const ComputedStyle& style);

// The offset at which `scrollable_area` shows `local_expose_rect`, which is in
// its box's coordinates, as the alignments have it. The content may not reach
// that far.
ScrollOffset GetScrollOffsetToExpose(
    const ScrollableArea& scrollable_area,
    const PhysicalRect& local_expose_rect,
    const PhysicalBoxStrut& expose_scroll_margin,
    const ScrollAlignment& align_x,
    const ScrollAlignment& align_y);

// Scrolls all that `target` is in so that `absolute_rect` of it shows, which is
// in the coordinates of its frame. The layout has to be up to date, and that of
// the frames around it is brought up to date here. The promise of `resolver`,
// if there is one, waits for each scroll. Returns whether layout only stands in
// for that of a frame that it came by, so the place may not be Chrome's.
bool ScrollRectToVisible(const LayoutObject& target,
                         const PhysicalRect& absolute_rect,
                         const ScrollIntoViewParams& params,
                         ScrollPromiseResolver* resolver = nullptr);

}  // namespace scroll_into_view_util

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLL_INTO_VIEW_UTIL_H_
