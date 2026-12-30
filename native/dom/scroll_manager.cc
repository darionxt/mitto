// Copyright 2016 The Chromium Authors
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
// Copyright (C) 2006 Apple Computer, Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/scroll_manager.h"

#include "base/functional/bind.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

ScrollDirectionPhysical ToPhysicalDirection(ScrollDirection direction,
                                            bool is_horizontal_writing_mode,
                                            bool is_flipped) {
  switch (direction) {
    case ScrollDirection::kScrollBlockDirectionBackward:
      if (is_horizontal_writing_mode) {
        return ScrollDirectionPhysical::kScrollUp;
      }
      return is_flipped ? ScrollDirectionPhysical::kScrollRight
                        : ScrollDirectionPhysical::kScrollLeft;
    case ScrollDirection::kScrollBlockDirectionForward:
      if (is_horizontal_writing_mode) {
        return ScrollDirectionPhysical::kScrollDown;
      }
      return is_flipped ? ScrollDirectionPhysical::kScrollLeft
                        : ScrollDirectionPhysical::kScrollRight;
    // Direction is already physical
    case ScrollDirection::kScrollUpIgnoringWritingMode:
      return ScrollDirectionPhysical::kScrollUp;
    case ScrollDirection::kScrollDownIgnoringWritingMode:
      return ScrollDirectionPhysical::kScrollDown;
    case ScrollDirection::kScrollLeftIgnoringWritingMode:
      return ScrollDirectionPhysical::kScrollLeft;
    case ScrollDirection::kScrollRightIgnoringWritingMode:
      return ScrollDirectionPhysical::kScrollRight;
  }
}

// CanScroll() and ScrollableArea::GetForScrolling(): what scrolls the content
// of `box`, the box of `node`, along an axis, or null.
ScrollableArea* GetForScrolling(Node& node, LayoutBox& box, bool is_vertical) {
  LayoutBox* const scrolling_box =
      node.IsElementNode()
          ? static_cast<Element&>(node).GetLayoutBoxForScrolling()
          : &box;
  if (!scrolling_box || !scrolling_box->IsScrollContainer() ||
      !(ScrollableAxes(*scrolling_box) &
        (is_vertical ? kPhysicalAxesVertical : kPhysicalAxesHorizontal))) {
    return nullptr;
  }
  return &scrolling_box->EnsureScrollableArea();
}

void ScrollFinished(
    const cppgc::WeakPersistent<ScrollableArea>& area,
    const cppgc::WeakPersistent<FrameScrolling>& frame_scrolling,
    bool via_key,
    ScrollableArea::ScrollCompletionMode completion_mode) {
  if (!area) {
    return;
  }
  bool enqueue_scrollend =
      completion_mode == ScrollableArea::ScrollCompletionMode::kFinished;
  // For key-triggered scrolls, we defer firing scrollend till the accompanying
  // keyup fires, unless the keyup happens before the scroll finishes.
  if (via_key && enqueue_scrollend && frame_scrolling &&
      frame_scrolling->DeferScrollEndToKeyUp(*area)) {
    enqueue_scrollend = false;
  }
  area->OnScrollFinished(enqueue_scrollend);
}

}  // namespace

// static
ScrollManager::LogicalScrollResult ScrollManager::LogicalScroll(
    Frame& frame,
    ScrollDirection direction,
    ScrollGranularity granularity,
    Node* start_node,
    bool via_key) {
  Document& document = frame.DomWindow()->GetDocument();
  // The layout needs to be up to date to determine if we can scroll.
  document.UpdateStyleAndLayout();
  const Node* node = start_node ? start_node : document.FocusedElement();
  if (!node) {
    if (const EventHandler* const event_handler =
            document.ExistingEventHandler()) {
      node = event_handler->MousePressNode();
    }
  }
  const LayoutObject* layout_object = node ? node->GetLayoutObject() : nullptr;
  if (!layout_object) {
    layout_object = document.GetLayoutView();
  }
  if (!layout_object) {
    return LogicalScrollResult::kBubbled;
  }

  // RecomputeScrollChain(): scrolling propagates along the containing block
  // chain and ends at the document.
  for (LayoutBox* box = layout_object->EnclosingBox(); box;
       box = box->ContainingBlock()) {
    Node* const box_node = box->GetNode();
    if (!box_node) {
      continue;
    }
    const ComputedStyle& style = box->Style();
    const ScrollDirectionPhysical physical_direction =
        ToPhysicalDirection(direction, box->IsHorizontalWritingMode(),
                            IsFlippedBlocksWritingMode(style.GetWritingMode()));
    const bool is_vertical =
        physical_direction == ScrollDirectionPhysical::kScrollUp ||
        physical_direction == ScrollDirectionPhysical::kScrollDown;
    if (ScrollableArea* const area =
            GetForScrolling(*box_node, *box, is_vertical)) {
      if (area->SnapForUserScroll(granularity, physical_direction) ||
          area->UserScroll(
              granularity, physical_direction,
              base::BindOnce(&ScrollFinished,
                             cppgc::WeakPersistent<ScrollableArea>(area),
                             cppgc::WeakPersistent<FrameScrolling>(
                                 &document.EnsureFrameScrolling()),
                             via_key))) {
        return LogicalScrollResult::kScrolled;
      }
      // If the box is scrollable, respect its overscroll-behavior to determine
      // whether the scroll should bubble to parent elements.
      const EOverscrollBehavior behavior = is_vertical
                                               ? style.OverscrollBehaviorY()
                                               : style.OverscrollBehaviorX();
      if (behavior != EOverscrollBehavior::kAuto &&
          behavior != EOverscrollBehavior::kChain) {
        return LogicalScrollResult::kContained;
      }
    }
  }
  return LogicalScrollResult::kBubbled;
}

// static
bool ScrollManager::BubblingScroll(Frame& frame,
                                   ScrollDirection direction,
                                   ScrollGranularity granularity,
                                   Node* start_node,
                                   bool via_key) {
  if (LogicalScroll(frame, direction, granularity, start_node, via_key) !=
      LogicalScrollResult::kBubbled) {
    return true;
  }
  // LocalFrame::BubbleLogicalScrollInParentFrame(). Chrome does that from
  // another process, whose answer the key does not wait for, for a frame of
  // another site.
  Frame* const parent = frame.Parent();
  HTMLFrameOwnerElement* const owner = frame.Owner();
  if (!parent || !owner || !parent->DomWindow() ||
      !parent->DomWindow()->HasDocument()) {
    return false;
  }
  return BubblingScroll(*parent, direction, granularity, owner,
                        /*via_key=*/false);
}

}  // namespace mitto
