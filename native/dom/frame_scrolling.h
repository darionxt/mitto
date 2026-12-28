// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2006 Apple Computer, Inc.
//           (C) 2001 Peter Kelly (pmk@post.com)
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
// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a frame's document has to do with scrolling as a whole: its parts of
// Blink's LocalFrameView and Document. It knows the areas that have scrolled,
// which each layout may move back, queues the events of a scroll for the steps
// of a frame that fire them, and tells the visual viewport of a new size.
//
// Blink lays out in every frame. A Page does so only for who would notice,
// which are the documents with something scrolled, whose content may come to
// reach less far, and those that listen for `resize` at the visual viewport.
//
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_context.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.cc
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.h
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.h

#ifndef MITTO_DOM_FRAME_SCROLLING_H_
#define MITTO_DOM_FRAME_SCROLLING_H_

#include <optional>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/container_state.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class LayoutView;
class Node;

// What FrameScrolling::KeepQueriedStateOf() keeps.
struct QueriedScrollState {
  CPPGC_DISALLOW_NEW();

 public:
  cppgc::WeakMember<Node> node;
  ContainerEdges last_scrolled;
  // Whether it had a SnappedQueryScrollSnapshot, which had these targets.
  bool has_snapshot = false;
  cppgc::WeakMember<Element> snapped_target_x;
  cppgc::WeakMember<Element> snapped_target_y;

  void Trace(cppgc::Visitor* visitor) const;
};

class FrameScrolling final : public cppgc::GarbageCollected<FrameScrolling> {
 public:
  explicit FrameScrolling(Document& document);
  FrameScrolling(const FrameScrolling&) = delete;
  FrameScrolling& operator=(const FrameScrolling&) = delete;
  ~FrameScrolling();

  void Trace(cppgc::Visitor* visitor) const;

  // Reports `what` a script asked for as a Known Gap, as it gives other
  // offsets than Chrome's.
  static void ReportKnownGap(std::string_view what);

  void AddScrollableArea(ScrollableArea& area);
  void RemoveScrollableArea(const ScrollableArea& area);
  // An element with an offset has lost its box and keeps it for the next one.
  void DidHideScroller(Element& element);
  // DisplayLockContext::StashScrollOffsetIfAvailable() and
  // RestoreScrollOffsetIfStashed(): the content of `element` is about to be
  // hidden, so that the next layout moves it to its start. The first one with
  // the content puts it back, also if it has moved or got another box since.
  void WillHideContentOf(Element& element);
  void RestoreStashedScrollOffsets();
  // That offset goes along with `element` as it leaves for another document.
  void DidMoveToNewDocument(const Element& element);
  // The box of `area` goes, as it is in hidden content, where Blink keeps it.
  // So the next area of its node has what queries for scroll-state() go by.
  void KeepQueriedStateOf(const ScrollableArea& area);
  void RestoreQueriedStateOf(ScrollableArea& area);
  void ForgetQueriedStateOf(const Node& node);
  void ForgetSnappedTarget(const Element& target);
  // SnappedQueryScrollSnapshot::SnappedEdgesOf() for a container in there.
  ContainerEdges KeptSnappedEdgesOf(const Element& container) const;
  // Element::RemovedFrom() in a moveBefore() of `root`: an element in it keeps
  // the offset of its box, but loses one that it kept from an earlier box.
  void WillMoveInDocument(const Node& root);

  // Whether anything in the document has scrolled so far. Until then every
  // offset is 0, whatever a layout would find.
  bool HasScrolled() const { return has_scrolled_; }
  // `area` has another offset than before.
  void DidScroll(const ScrollableArea& area, ScrollType type);

  // The end of a layout of the document: each area goes back to where its
  // content still reaches.
  void ClampScrollOffsets();
  // Document::DisplayNoneChangedForFrame() and
  // LayoutView::CacheScrollDimensions(): the element of the frame has no box
  // any more, and `view` is about to go with the document's boxes. In Blink the
  // view stays, and the next layout moves it to its start, as it is empty then.
  // No layout comes to one that `is_hidden` (Document::IsInHiddenFrame()), so
  // that one stays where it is.
  void WillHideViewport(const LayoutView& view, bool is_hidden);
  // LayoutView::UpdateAfterLayout(): the first pass of the first layout after
  // that puts the viewport back, if there is as much to scroll as there was. An
  // automatic scrollbar is not there yet, so content that one had made narrower
  // is not as wide as it was, and stays at its start.
  void RestoreHiddenViewport(LayoutView& view);
  // The areas that a layout goes through and whose content is to stay where it
  // is, each of which asks once, and the scrolls that keep it there, once the
  // layout is done.
  void EnqueueScrollAnchoringAdjustment(ScrollableArea& area);
  void PerformScrollAnchoringAdjustments();
  // What an area owes for such a move: its events, which the frame after the
  // next lifecycle dispatches. The end of a frame, and the layout that a frame
  // does there, queue those of every area.
  void SetNeedsEnqueueDeferredScrollEvent(ScrollableArea& area);
  void ProcessDeferredScrollEvents();

  // A layout, a style or the document's :target changed something that says
  // where a scroll container snaps to, which UpdateSnapContainers() then looks
  // at. Only for a document that MayScrollSnap().
  void SetNeedsSnapUpdate() { needs_snap_update_ = true; }
  // The end of a layout, once the viewport is where a navigation has it.
  void UpdateSnapContainers();

  // Document::EnqueueScrollEventForNode() and EnqueueScrollEndEventForNode().
  void EnqueueScrollEvent(Node& target);
  void EnqueueScrollEndEvent(Node& target);
  // EnqueueScrollSnapChangeEvent() and EnqueueScrollSnapChangingEvent(), as
  // `type` says, with the elements that `target` snaps to along each axis, or
  // null.
  void EnqueueSnapEvent(Node& target,
                        const char16_t* type,
                        Element* block_target,
                        Element* inline_target);

  // What Blink's KeyboardEventManager keeps of the scroll of a key, whose
  // `scrollend` waits for the key to come up.
  //
  // A key is about to scroll. If a newer scroll begins before the keyup event
  // of the one before it, that one has no `scrollend` any more.
  void WillScrollByKey() { key_scroll_end_target_ = nullptr; }
  // The key of `key_code` has scrolled something, in this document or in one
  // around it.
  void DidScrollByKey(int key_code);
  // The scroll of a key in `area` has ended. Returns whether its `scrollend`
  // waits, which it does while the key is down.
  bool DeferScrollEndToKeyUp(ScrollableArea& area);
  void DidReleaseKey(int key_code);

  // LocalFrameView::AddAnimatingScrollableArea(): a smooth scroll of `area`
  // needs the steps of the next frames, until ScrollableArea::NeedsFrames()
  // says no. Returns false if the document has no frames to come.
  bool AddAnimatingScrollableArea(ScrollableArea& area);
  // Whether a smooth scroll is on its way, which may not have moved anything
  // yet.
  bool HasAnimatingScrollableAreas() const {
    return !animating_scrollable_areas_.empty();
  }
  // The document's frames end, as its window goes or has another document. The
  // smooth scrolls end too, as Document::Shutdown() takes their boxes away in
  // Blink: who waits for the end of one keeps the window alive until then.
  void CancelScrollAnimations();
  // The start of a frame, before any event: what Chrome's compositor scrolled
  // since the last one.
  void ApplyCompositorUpdate(base::TimeTicks frame_time);
  // LocalFrameView::ServiceScrollAnimations().
  void ServiceScrollAnimations(base::TimeTicks frame_time);

  // LocalFrameView::GetScrollableArea()->VisibleContentRect(): the size of the
  // viewport of `document` without its scrollbars, as the last layout left
  // them, in layout's pixels. A frame's leaves out a reserved
  // scrollbar-gutter too, and a top-level one's, the visual viewport, does
  // not.
  static gfx::Size VisibleViewportSize(const Document& document);
  // LocalFrameView::PerformPostLayoutTasks() and
  // Document::EnqueueVisualViewportResizeEvent(): a layout is done, which tells
  // of scrollbars that came or went. Of another size of a frame,
  // Document::LayoutViewportWasResized() does.
  void DidLayout();

  // The visual viewport, or the window of a frame, has got its first listener
  // for `resize`, or lost its last one, or a media query of a frame one for
  // `change`.
  void ResizeListenersChanged();

  // For the next frames: a layout for each change that one of the two above
  // has to hear of.
  void RequestLayouts();

  // Whether the visual viewport, or the window of a frame, has a listener for
  // `resize`, or a media query of a frame that goes by the viewport one for
  // `change`.
  bool AwaitsResize() const;

 private:
  // LayoutView::CachedScrollDimensions.
  struct HiddenViewport {
    PhysicalSize contents_size;
    gfx::Point origin;
    ScrollOffset offset;
    // Another one if the last layout moved the viewport and the page has not
    // heard of that yet.
    ScrollOffset last_committed_offset;
    // The page hears of no move, as there is none.
    bool stays = false;
  };

  // DisplayLockContext::stashed_scroll_offset_.
  struct StashedOffset {
    CPPGC_DISALLOW_NEW();

   public:
    cppgc::WeakMember<Element> element;
    ScrollOffset offset;

    void Trace(cppgc::Visitor* visitor) const;
  };

  // Whether a layout can move some area, also one that is yet to come back.
  bool IsAnywhereScrolled();
  bool VisualViewportAwaitsResize() const;
  // The document around that of a frame, or null.
  Document* DocumentAround() const;
  void EnqueueEvent(Node& target, const char16_t* type);
  // LocalFrameView::UpdateCompositorScrollAnimations(), at the end of a frame.
  void UpdateCompositorScrollAnimations();
  // What VisibleViewportSize() leaves out of the viewport of `document`.
  static gfx::Size SizeOfScrollbars(const Document& document);
  // Has the end of the next frame call that.
  void RequestAnimationSteps();
  // Has the end of the next frame call ProcessDeferredScrollEvents().
  void RequestDeferredScrollEvents();

  const cppgc::Member<Document> document_;
  HeapVector<ScrollableArea> scrollable_areas_;
  HeapVector<ScrollableArea> anchoring_adjustments_;
  HeapVector<ScrollableArea> deferred_scroll_events_;
  HeapVector<ScrollableArea> animating_scrollable_areas_;
  // Those without a box, and some that keep no offset any more.
  HeapVector<Element> hidden_scrollers_;
  // Those whose content is hidden, which had scrolled before, also while they
  // are out of the document.
  HeapValueVector<StashedOffset> stashed_offsets_;
  HeapValueVector<QueriedScrollState> queried_states_;
  // Set while the frame has no box, if its viewport had scrolled.
  std::optional<HiddenViewport> hidden_viewport_;
  // Whether the viewport owes the events of the move to its start as the frame
  // lost its box. If it has an area again, that knows whether they are due.
  bool hidden_viewport_owes_events_ = false;
  // SizeOfScrollbars() after the last layout that told of itself, or before the
  // first, once a listener waits for that one.
  std::optional<gfx::Size> size_of_scrollbars_;
  // scrollend_event_target_, last_scrolling_keycode_ and
  // has_pending_scrollend_on_key_up_.
  cppgc::WeakMember<ScrollableArea> key_scroll_end_target_;
  int last_scrolling_key_code_ = 0;
  bool has_pending_scroll_end_on_key_up_ = false;
  bool has_scrolled_ = false;
  bool needs_snap_update_ = false;
  bool has_requested_animation_steps_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_SCROLLING_H_
