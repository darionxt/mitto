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

#include "mitto/dom/frame_scrolling.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/media_query_matcher.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/node.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/snap_event.h"
#include "mitto/dom/snapped_query_scroll_snapshot.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/visual_viewport.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/container_state.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scroll_anchor.h"
#include "mitto/layout/snap_coordinator.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

void FrameScrolling::StashedOffset::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element);
}

void QueriedScrollState::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node);
  visitor->Trace(snapped_target_x);
  visitor->Trace(snapped_target_y);
}

FrameScrolling::FrameScrolling(Document& document) : document_(&document) {}

FrameScrolling::~FrameScrolling() = default;

void FrameScrolling::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(scrollable_areas_);
  visitor->Trace(anchoring_adjustments_);
  visitor->Trace(deferred_scroll_events_);
  visitor->Trace(animating_scrollable_areas_);
  visitor->Trace(hidden_scrollers_);
  visitor->Trace(stashed_offsets_);
  visitor->Trace(queried_states_);
  visitor->Trace(key_scroll_end_target_);
}

// static
void FrameScrolling::ReportKnownGap(std::string_view what) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // A test's isolate has no Page's data.
  if (isolate && bindings::PerIsolateData::FeaturesOf(isolate)) {
    bindings::PerIsolateData::From(isolate)->ReportKnownGapOfBehaviour(what);
  }
}

void FrameScrolling::AddScrollableArea(ScrollableArea& area) {
  scrollable_areas_.push_back(&area);
  RestoreQueriedStateOf(area);
  if (hidden_viewport_ && hidden_viewport_owes_events_ && area.IsViewport()) {
    // No `scroll` has told of the move away, which only one to elsewhere does.
    area.SetLastCommittedScrollOffset(hidden_viewport_->last_committed_offset);
  }
  if (!area.GetScrollOffset().IsZero()) {
    // One that comes back with the offset that its element kept.
    RequestLayouts();
  }
}

void FrameScrolling::RemoveScrollableArea(const ScrollableArea& area) {
  const auto is_area = [&area](const ScrollableArea* other) {
    return other == &area;
  };
  scrollable_areas_.EraseIf(is_area);
  anchoring_adjustments_.EraseIf(is_area);
  deferred_scroll_events_.EraseIf(is_area);
  animating_scrollable_areas_.EraseIf(is_area);
}

void FrameScrolling::DidHideScroller(Element& element) {
  hidden_scrollers_.push_back(&element);
}

void FrameScrolling::WillHideContentOf(Element& element) {
  const auto* const box = DynamicTo<LayoutBox>(element.GetLayoutObject());
  const ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr;
  if (!area || area->GetScrollOffset().IsZero()) {
    return;
  }
  for (StashedOffset& stashed : stashed_offsets_) {
    if (stashed.element == &element) {
      stashed.offset = area->GetScrollOffset();
      return;
    }
  }
  StashedOffset stashed;
  stashed.element = &element;
  stashed.offset = area->GetScrollOffset();
  stashed_offsets_.push_back(stashed);
}

void FrameScrolling::RestoreStashedScrollOffsets() {
  for (size_t i = 0; i < stashed_offsets_.size();) {
    const StashedOffset stashed = stashed_offsets_[i];
    const Element* const element = stashed.element.Get();
    auto* const box =
        element ? DynamicTo<LayoutBox>(element->GetLayoutObject()) : nullptr;
    // A new box has no scrollable area yet.
    const bool shows_content = box && box->IsScrollContainer() &&
                               !HidesContent(*element, box->Style());
    if (element && !shows_content) {
      ++i;
      continue;
    }
    stashed_offsets_.EraseAt(i);
    if (shows_content) {
      box->EnsureScrollableArea().SetAnchoringScrollOffset(stashed.offset);
    }
  }
}

void FrameScrolling::DidMoveToNewDocument(const Element& element) {
  for (size_t i = 0; i < stashed_offsets_.size(); ++i) {
    if (stashed_offsets_[i].element == &element) {
      Document& document = element.GetDocument();
      FrameScrolling& scrolling = document.EnsureFrameScrolling();
      scrolling.stashed_offsets_.push_back(stashed_offsets_[i]);
      stashed_offsets_.EraseAt(i);
      // A layout there scrolls it, though nothing in there has scrolled yet.
      scrolling.has_scrolled_ = true;
      document.RequestLayoutAtNextChange(LayoutReason::kScrollOffsets);
      return;
    }
  }
}

void FrameScrolling::KeepQueriedStateOf(const ScrollableArea& area) {
  Node* const node = area.GetLayoutBox()->GetNode();
  if (!node ||
      (area.LastScrolled().IsNone() && !area.GetSnappedQueryScrollSnapshot())) {
    return;
  }
  ForgetQueriedStateOf(*node);
  QueriedScrollState state;
  state.node = node;
  state.last_scrolled = area.LastScrolled();
  if (const SnappedQueryScrollSnapshot* const snapshot =
          area.GetSnappedQueryScrollSnapshot()) {
    state.has_snapshot = true;
    state.snapped_target_x = snapshot->TargetX();
    state.snapped_target_y = snapshot->TargetY();
  }
  queried_states_.push_back(state);
}

void FrameScrolling::RestoreQueriedStateOf(ScrollableArea& area) {
  const Node* const node = area.GetLayoutBox()->GetNode();
  for (size_t i = 0; node && i < queried_states_.size(); ++i) {
    if (queried_states_[i].node == node) {
      const QueriedScrollState state = queried_states_[i];
      queried_states_.EraseAt(i);
      area.RestoreLastScrolled(state.last_scrolled);
      if (state.has_snapshot) {
        area.EnsureSnappedQueryScrollSnapshot().RestoreTargets(
            state.snapped_target_x.Get(), state.snapped_target_y.Get());
      }
      return;
    }
  }
}

void FrameScrolling::ForgetQueriedStateOf(const Node& node) {
  // Those of nodes that are gone go with it.
  for (size_t i = queried_states_.size(); i > 0; --i) {
    if (!queried_states_[i - 1].node || queried_states_[i - 1].node == &node) {
      queried_states_.EraseAt(i - 1);
    }
  }
}

void FrameScrolling::ForgetSnappedTarget(const Element& target) {
  for (QueriedScrollState& state : queried_states_) {
    if (state.snapped_target_x == &target) {
      state.snapped_target_x = nullptr;
    }
    if (state.snapped_target_y == &target) {
      state.snapped_target_y = nullptr;
    }
  }
}

ContainerEdges FrameScrolling::KeptSnappedEdgesOf(
    const Element& container) const {
  ContainerEdges edges;
  for (const QueriedScrollState& state : queried_states_) {
    const Node* const node = state.node.Get();
    if (node && node->IsElementNode() &&
        static_cast<const Element*>(node)->HasStyleWithoutScrolling()) {
      continue;
    }
    if (state.snapped_target_x == &container) {
      edges.horizontal = kContainerEdgeBoth;
    }
    if (state.snapped_target_y == &container) {
      edges.vertical = kContainerEdgeBoth;
    }
  }
  return edges;
}

void FrameScrolling::WillMoveInDocument(const Node& root) {
  for (size_t i = 0; i < hidden_scrollers_.size(); ++i) {
    if (root.IsShadowIncludingInclusiveAncestorOf(*hidden_scrollers_[i])) {
      hidden_scrollers_[i]->SetSavedLayerScrollOffset(ScrollOffset());
    }
  }
}

void FrameScrolling::DidScroll(const ScrollableArea& area, ScrollType type) {
  has_scrolled_ = true;
  RequestLayouts();
  const Window* const window = document_->DefaultView();
  if (AnimationFrameController* const frames =
          window ? window->GetAnimationFrames() : nullptr) {
    frames->SetNeedsCommit();
  }
  document_->DidScroll();
  if (PaintTiming* const timing = document_->GetPaintTiming()) {
    timing->NotifyScroll(type);
  }
  document_->EnsureNavigationScroll().DidScroll(area.IsViewport(), type);
}

void FrameScrolling::ClampScrollOffsets() {
  // No script runs meanwhile, and no area comes or goes.
  for (size_t i = 0; i < scrollable_areas_.size(); ++i) {
    scrollable_areas_[i]->ClampScrollOffsetAfterOverflowChange();
  }
}

void FrameScrolling::WillHideViewport(const LayoutView& view, bool is_hidden) {
  const ScrollableArea* const area = view.GetScrollableArea();
  if (area && is_hidden) {
    KeepQueriedStateOf(*area);
  }
  if (!area || (area->GetScrollOffset().IsZero() &&
                area->LastCommittedScrollOffset().IsZero())) {
    return;
  }
  hidden_viewport_ =
      HiddenViewport{.contents_size = ScrollContainerOverflowRect(view).size,
                     .origin = ScrollOrigin(view),
                     .offset = area->GetScrollOffset(),
                     .last_committed_offset = area->LastCommittedScrollOffset(),
                     .stays = is_hidden};
  if (is_hidden) {
    return;
  }
  // As a layout of the empty view would, which moves it by
  // ScrollType::kClamping.
  RequestDeferredScrollEvents();
  hidden_viewport_owes_events_ = true;
}

void FrameScrolling::RestoreHiddenViewport(LayoutView& view) {
  if (!hidden_viewport_) {
    return;
  }
  ScrollableArea& area = view.EnsureScrollableArea();
  const HiddenViewport hidden = *std::exchange(hidden_viewport_, std::nullopt);
  if (hidden.stays) {
    area.SetLastCommittedScrollOffset(hidden.last_committed_offset);
    area.SetAnchoringScrollOffset(hidden.offset);
    return;
  }
  // Only restore scroll offset if the scroll dimensions match.
  if (ScrollContainerOverflowRect(view).size == hidden.contents_size &&
      ScrollOrigin(view) == hidden.origin) {
    area.SetProgrammaticScrollOffset(hidden.offset, ScrollBehavior::kInstant);
  }
}

void FrameScrolling::EnqueueScrollAnchoringAdjustment(ScrollableArea& area) {
  anchoring_adjustments_.push_back(&area);
}

void FrameScrolling::PerformScrollAnchoringAdjustments() {
  const HeapValueVector<cppgc::Member<ScrollableArea>> areas =
      anchoring_adjustments_.ToVector();
  anchoring_adjustments_.clear();
  for (ScrollableArea* const area : areas) {
    ScrollAnchor& anchor = *area->GetScrollAnchor();
    // The CSS scroll-start property should take precedence over scroll
    // anchoring.
    if (area->IsApplyingScrollStart()) {
      anchor.CancelAdjustment();
    } else {
      anchor.Adjust();
    }
  }
}

void FrameScrolling::SetNeedsEnqueueDeferredScrollEvent(ScrollableArea& area) {
  if (std::ranges::contains(deferred_scroll_events_.ToStdVector(), &area)) {
    return;
  }
  RequestDeferredScrollEvents();
  deferred_scroll_events_.push_back(&area);
}

void FrameScrolling::RequestDeferredScrollEvents() {
  const bool is_requested =
      !deferred_scroll_events_.empty() || hidden_viewport_owes_events_;
  Window* const window = document_->DefaultView();
  if (!is_requested && window) {
    window->RequestPostLifecycleSteps(base::BindOnce(
        [](const cppgc::WeakPersistent<FrameScrolling>& frame_scrolling) {
          if (frame_scrolling) {
            frame_scrolling->ProcessDeferredScrollEvents();
          }
        },
        cppgc::WeakPersistent<FrameScrolling>(this)));
  }
}

void FrameScrolling::ProcessDeferredScrollEvents() {
  // Holds the areas while their events are made, as the list no longer does.
  const HeapValueVector<cppgc::Member<ScrollableArea>> areas =
      deferred_scroll_events_.ToVector();
  deferred_scroll_events_.clear();
  for (ScrollableArea* const area : areas) {
    area->ProcessDeferredScrollEvents();
  }
  if (std::exchange(hidden_viewport_owes_events_, false)) {
    const LayoutView* const view = document_->GetLayoutView();
    if (ScrollableArea* const area =
            view ? view->GetScrollableArea() : nullptr) {
      area->ProcessDeferredScrollEvents();
    } else {
      EnqueueScrollEvent(*document_);
      EnqueueScrollEndEvent(*document_);
    }
  }
}

void FrameScrolling::UpdateSnapContainers() {
  LayoutView* const view = document_->GetLayoutView();
  if (view && std::exchange(needs_snap_update_, false)) {
    snap_coordinator::UpdateSnapContainers(*view);
  }
}

void FrameScrolling::EnqueueScrollEvent(Node& target) {
  EnqueueEvent(target, u"scroll");
}

void FrameScrolling::EnqueueScrollEndEvent(Node& target) {
  EnqueueEvent(target, u"scrollend");
}

void FrameScrolling::EnqueueEvent(Node& target, const char16_t* type) {
  Window* const window = document_->DefaultView();
  if (!window) {
    return;
  }
  // Per the W3C CSSOM View Module only scroll events fired at the document
  // should bubble.
  bindings::EventInit init;
  init.bubbles = target.IsDocumentNode();
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  window->EnqueuePerFrameEvent(target, *event);
}

void FrameScrolling::DidScrollByKey(int key_code) {
  last_scrolling_key_code_ = key_code;
  has_pending_scroll_end_on_key_up_ = true;
}

bool FrameScrolling::DeferScrollEndToKeyUp(ScrollableArea& area) {
  if (!has_pending_scroll_end_on_key_up_) {
    return false;
  }
  key_scroll_end_target_ = &area;
  return true;
}

void FrameScrolling::DidReleaseKey(int key_code) {
  if (key_code != last_scrolling_key_code_) {
    return;
  }
  ScrollableArea* const area = key_scroll_end_target_.Get();
  key_scroll_end_target_ = nullptr;
  last_scrolling_key_code_ = 0;
  has_pending_scroll_end_on_key_up_ = false;
  if (area) {
    area->OnScrollFinished(/*enqueue_scrollend=*/true);
  }
}

void FrameScrolling::EnqueueSnapEvent(Node& target,
                                      const char16_t* type,
                                      Element* block_target,
                                      Element* inline_target) {
  if (Window* const window = document_->DefaultView()) {
    window->EnqueuePerFrameEvent(
        target, *SnapEvent::CreateTrusted(type, target.IsDocumentNode(),
                                          block_target, inline_target));
  }
}

bool FrameScrolling::AddAnimatingScrollableArea(ScrollableArea& area) {
  const Window* const window = document_->DefaultView();
  if (!window || !window->GetAnimationFrames()) {
    return false;
  }
  if (!std::ranges::contains(animating_scrollable_areas_.ToStdVector(),
                             &area)) {
    animating_scrollable_areas_.push_back(&area);
  }
  RequestAnimationSteps();
  return true;
}

void FrameScrolling::CancelScrollAnimations() {
  for (ScrollableArea* const area : animating_scrollable_areas_.ToVector()) {
    area->CancelProgrammaticScrollAnimation();
  }
  animating_scrollable_areas_.clear();
}

void FrameScrolling::ApplyCompositorUpdate(base::TimeTicks frame_time) {
  for (ScrollableArea* const area : animating_scrollable_areas_.ToVector()) {
    area->ApplyCompositorUpdate(frame_time);
  }
}

void FrameScrolling::ServiceScrollAnimations(base::TimeTicks frame_time) {
  for (ScrollableArea* const area : animating_scrollable_areas_.ToVector()) {
    area->ServiceScrollAnimations(frame_time);
  }
}

void FrameScrolling::RequestAnimationSteps() {
  Window* const window = document_->DefaultView();
  if (has_requested_animation_steps_ || !window) {
    return;
  }
  has_requested_animation_steps_ = true;
  window->RequestPostLifecycleSteps(base::BindOnce(
      [](const cppgc::WeakPersistent<FrameScrolling>& frame_scrolling) {
        if (frame_scrolling) {
          frame_scrolling->UpdateCompositorScrollAnimations();
        }
      },
      cppgc::WeakPersistent<FrameScrolling>(this)));
}

void FrameScrolling::UpdateCompositorScrollAnimations() {
  has_requested_animation_steps_ = false;
  const Window* const window = document_->DefaultView();
  const AnimationFrameController* const frames =
      window ? window->GetAnimationFrames() : nullptr;
  if (!frames || animating_scrollable_areas_.empty()) {
    return;
  }
  // Each frame of Blink's ends with a layout, which may take a box away or
  // leave it less to scroll. Its events are due as for UpdateLayoutInFrame().
  document_->UpdateStyleAndLayout();
  ProcessDeferredScrollEvents();
  const base::TimeDelta frame_interval =
      base::Hertz(window->Start().refresh_rate);
  for (ScrollableArea* const area : animating_scrollable_areas_.ToVector()) {
    area->UpdateCompositorScrollAnimations(frames->FrameTime(), frame_interval);
  }
  animating_scrollable_areas_.EraseIf(
      [](const ScrollableArea* area) { return !area->NeedsFrames(); });
  if (!animating_scrollable_areas_.empty()) {
    RequestAnimationSteps();
  }
}

// static
gfx::Size FrameScrolling::VisibleViewportSize(const Document& document) {
  if (const LayoutView* const view = document.GetLayoutView()) {
    const Window* const window = document.DefaultView();
    const Frame* const frame = window ? window->GetFrame() : nullptr;
    return frame && frame->Parent() ? VisibleContentSize(*view)
                                    : ViewportClientSize(*view);
  }
  // A frame without a box has the size that it had, which is none before it
  // first gets one. A script that reads a style there makes the engine alone.
  return document.HasHadLayoutView()
             ? ToRoundedSize(
                   document.GetStyleEngine()->InitialContainingBlockSize())
             : gfx::Size();
}

// static
gfx::Size FrameScrolling::SizeOfScrollbars(const Document& document) {
  const LayoutView* const view = document.GetLayoutView();
  if (!view) {
    return gfx::Size();
  }
  const gfx::Size size = ToRoundedSize(view->InitialContainingBlockSize());
  const gfx::Size visible_size = VisibleViewportSize(document);
  return gfx::Size(size.width() - visible_size.width(),
                   size.height() - visible_size.height());
}

void FrameScrolling::DidLayout() {
  const gfx::Size size = SizeOfScrollbars(*document_);
  const std::optional<gfx::Size> old_size =
      std::exchange(size_of_scrollbars_, size);
  if (old_size && *old_size != size && VisualViewportAwaitsResize()) {
    Window& window = *document_->DefaultView();
    Event* const event = Event::Create(u"resize", bindings::EventInit());
    event->SetTrusted(true);
    window.EnqueuePerFrameEvent(*window.VisualViewport(), *event);
  }
}

void FrameScrolling::ResizeListenersChanged() {
  if (!AwaitsResize()) {
    return;
  }
  Window& window = *document_->DefaultView();
  window.AwaitFirstLayoutSize();
  if (window.AwaitsFirstLayoutSize()) {
    document_->RequestLayoutInFrame(LayoutReason::kResize);
    if (Document* const around = DocumentAround()) {
      around->RequestLayoutInFrame(LayoutReason::kSizesOfFrames);
    }
  } else if (document_->LoadEventFinished()) {
    // Blink has laid the document out by now, and this listener hears of what
    // changes from here on, so not of a first layout that only it asks for.
    if (!size_of_scrollbars_ && document_->DidFirstLayout()) {
      size_of_scrollbars_ = SizeOfScrollbars(*document_);
    }
    document_->UpdateStyleAndLayout();
  } else {
    if (!window.HasLayoutSize()) {
      // One of Blink's frames has given the viewport its first size by now, 0
      // by 0 without a box, and this listener hears of what changes from here
      // on.
      window.UpdateViewportSize();
    }
    if (!size_of_scrollbars_) {
      size_of_scrollbars_ = SizeOfScrollbars(*document_);
    }
    document_->RequestLayoutInFrame(LayoutReason::kResize);
  }
  RequestLayouts();
}

void FrameScrolling::RequestLayouts() {
  if (IsAnywhereScrolled()) {
    document_->RequestLayoutAtNextChange(LayoutReason::kScrollOffsets);
  }
  if (AwaitsResize()) {
    document_->RequestLayoutAtNextChange(LayoutReason::kResize);
    if (Document* const around = DocumentAround()) {
      around->RequestLayoutAtNextChange(LayoutReason::kSizesOfFrames);
    }
  }
}

bool FrameScrolling::IsAnywhereScrolled() {
  // An element gives its offset to its next box, and loses it as it leaves the
  // tree.
  hidden_scrollers_.EraseIf([](const Element* element) {
    return element->SavedLayerScrollOffset().IsZero();
  });
  if (hidden_viewport_ || !hidden_scrollers_.empty()) {
    return true;
  }
  for (const StashedOffset& stashed : stashed_offsets_) {
    if (stashed.element && stashed.element->IsConnected()) {
      return true;
    }
  }
  for (size_t i = 0; i < scrollable_areas_.size(); ++i) {
    if (!scrollable_areas_[i]->GetScrollOffset().IsZero()) {
      return true;
    }
  }
  return false;
}

bool FrameScrolling::VisualViewportAwaitsResize() const {
  const Window* const window = document_->DefaultView();
  const VisualViewport* const visual_viewport =
      window ? window->ExistingVisualViewport() : nullptr;
  return visual_viewport && visual_viewport->HasEventListeners(u"resize");
}

Document* FrameScrolling::DocumentAround() const {
  const Window* const window = document_->DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  return owner ? &owner->GetDocument() : nullptr;
}

bool FrameScrolling::AwaitsResize() const {
  if (VisualViewportAwaitsResize()) {
    return true;
  }
  const Window* const window = document_->DefaultView();
  if (!window || !window->IsInFrame()) {
    return false;
  }
  const MediaQueryMatcher* const matcher = document_->GetMediaQueryMatcher();
  return window->HasEventListeners(u"resize") ||
         (matcher && matcher->AwaitsResize());
}

}  // namespace mitto
