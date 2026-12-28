// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_context.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc

#include "mitto/dom/display_lock_context.h"

#include <algorithm>
#include <utility>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/content_visibility_auto_state_change_event.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/window_task.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/scroll_anchor.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// Element::ShouldUpdateLastRememberedInlineSize() and ...BlockSize(). The scope
// of a view transition remembers both while the callback runs, as
// ComputedStyle::EffectiveContainIntrinsicWidth() says.
bool RemembersInlineSize(const ComputedStyle& style) {
  return style.ContainIntrinsicInlineSize().HasAuto() ||
         style.HasSizeContainmentForViewTransitionScope();
}

bool RemembersBlockSize(const ComputedStyle& style) {
  return style.ContainIntrinsicBlockSize().HasAuto() ||
         style.HasSizeContainmentForViewTransitionScope();
}

bool GivesNoBox(const ComputedStyle& style) {
  return style.IsEnsuredInDisplayNone() || style.Display() == EDisplay::kNone;
}

// Whether `node` is `element`, or in it in the flat tree.
bool IsInclusiveFlatTreeDescendantOf(const Node* node, const Element& element) {
  for (; node; node = node->FlatTreeParent()) {
    if (node == &element) {
      return true;
    }
  }
  return false;
}

}  // namespace

// static
scoped_refptr<const ComputedStyle> DisplayLockContext::DidStyle(
    Element& element,
    scoped_refptr<const ComputedStyle> style) {
  DisplayLockContext* context = element.GetDisplayLockContext();
  if (GivesNoBox(*style)) {
    if (context) {
      context->DidLoseStyle();
    }
    return style;
  }
  const bool is_auto = style->ContentVisibility() == EContentVisibility::kAuto;
  if (!context) {
    if (!is_auto && !RemembersInlineSize(*style) &&
        !RemembersBlockSize(*style)) {
      return style;
    }
    context = &element.EnsureDisplayLockContext();
  }

  const base::AutoReset<bool> is_styling(&context->is_styling_, true);
  if (const ComputedStyle* const last = element.BoxStyle();
      is_auto && !context->is_auto_ && last &&
      last->ContentVisibility() == EContentVisibility::kHidden) {
    // It has skipped them all along, of which the event says nothing.
    context->is_locked_ = HidesContent(element, *last);
  }
  context->SetRequestedState(is_auto);
  if (context->is_locked_) {
    ComputedStyleBuilder builder(*style);
    builder.SetSkipsContents(true);
    if (const ComputedStyle& base_style = style->BaseStyleOrThis();
        &base_style != style.get()) {
      builder.SetBaseStyle(base::WrapRefCounted(&base_style));
    }
    style = builder.BuildStyle();
  }
  context->ProcessContainIntrinsicSizeChanges(*style);

  // DidStyleSelf().
  if (!MaySkipContents(element, *style)) {
    // ForceUnlockIfNeeded().
    if (context->is_locked_) {
      context->Unlock();
      context->SetRequestedState(/*is_auto=*/false);
    }
  } else if (!context->is_locked_ && context->is_auto_) {
    context->UpdateActivationObservationIfNeeded();
    context->NotifyRenderAffectingStateChanged();
  }
  return style;
}

DisplayLockContext::DisplayLockContext(Element& element) : element_(&element) {
  GetDocumentState().AddDisplayLockContext(*this);
  DetermineIfSubtreeHasFocus();
  DetermineIfSubtreeHasSelection();
  DetermineIfSubtreeHasTopLayerElement();
}

DisplayLockContext::~DisplayLockContext() = default;

void DisplayLockContext::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  placed_by_anchors_.Trace(visitor);
}

Document& DisplayLockContext::GetDocument() const {
  return element_->GetDocument();
}

DisplayLockDocumentState& DisplayLockContext::GetDocumentState() const {
  return GetDocument().EnsureDisplayLockDocumentState();
}

bool DisplayLockContext::ConnectedToView() const {
  return element_->IsConnected() && GetDocument().GetFrame();
}

void DisplayLockContext::DidLoseStyle() {
  // The last remembered sizes stay without a style.
  GetDocumentState().UnobserveForIntrinsicSize(*element_);
  const base::AutoReset<bool> is_styling(&is_styling_, true);
  SetRequestedState(/*is_auto=*/false);
}

void DisplayLockContext::SetRequestedState(bool is_auto) {
  if (is_auto_ == is_auto) {
    return;
  }
  is_auto_ = is_auto;
  if (is_auto) {
    had_any_viewport_intersection_notifications_ = false;
  }
  SetRenderAffectingState(RenderAffectingState::kLockRequested, is_auto);
  // In a new state, we might need to either start or stop observing viewport
  // intersections.
  UpdateActivationObservationIfNeeded();
  // If we needed a deferred not intersecting signal from 'auto' mode, we can
  // set that to false, since the mode has switched to something else.
  needs_deferred_not_intersecting_signal_ = false;
  NotifyRenderAffectingStateChanged();
}

void DisplayLockContext::ProcessContainIntrinsicSizeChanges(
    const ComputedStyle& style) {
  const bool remembers_block_size = RemembersBlockSize(style);
  const bool remembers_inline_size = RemembersInlineSize(style);
  if (!remembers_block_size) {
    last_remembered_block_size_.reset();
  }
  if (!remembers_inline_size) {
    last_remembered_inline_size_.reset();
  }
  // The only case where we _don't_ record new sizes is if we're skipping
  // contents.
  if ((remembers_block_size || remembers_inline_size) && !is_locked_ &&
      style.ContentVisibility() != EContentVisibility::kHidden) {
    GetDocumentState().ObserveForIntrinsicSize(*element_);
  } else {
    GetDocumentState().UnobserveForIntrinsicSize(*element_);
  }
}

void DisplayLockContext::UpdateActivationObservationIfNeeded() {
  // We require observation if we are in 'auto' mode and we're connected to a
  // view.
  const bool should_observe = is_auto_ && ConnectedToView();
  if (is_observed_ == should_observe) {
    return;
  }
  is_observed_ = should_observe;

  // Reset viewport intersection notification state, so that if we're observing
  // again, the next observation will be synchronous.
  had_any_viewport_intersection_notifications_ = false;
  last_threshold_index_.reset();

  if (should_observe) {
    GetDocumentState().DidStartObservingViewport();
  } else {
    // If we're not listening to viewport intersections, then we can assume
    // we're not intersecting:
    // 1. We might not be connected, in which case we're not intersecting.
    // 2. We might not be in 'auto' mode. which means that this doesn't affect
    //    anything consequential but acts as a reset should we switch back to
    //    the 'auto' mode.
    SetRenderAffectingState(RenderAffectingState::kIntersectsViewport, false);
  }
}

bool DisplayLockContext::NeedsLifecycleNotifications() const {
  return needs_deferred_not_intersecting_signal_ ||
         render_affecting_state_.Has(
             RenderAffectingState::kAutoStateUnlockedUntilLifecycle) ||
         has_pending_subtree_checks_ || has_pending_clear_has_top_layer_;
}

bool DisplayLockContext::AwaitsLifecycleUpdate() const {
  return keep_unlocked_count_ > 0 || has_pending_subtree_checks_ ||
         has_pending_clear_has_top_layer_;
}

void DisplayLockContext::Lock() {
  DCHECK(!is_locked_);
  is_locked_ = true;

  // If we're not connected, then we don't have to do anything else. Otherwise,
  // we need to ensure that we update our style to check for containment later.
  // The boxes of what is in the top layer from inside go with that.
  if (!ConnectedToView()) {
    return;
  }
  InvalidateStyle();
  ScheduleStateChangeEventIfNeeded();
  if (LayoutObject* const box = element_->GetLayoutObject()) {
    // The user may scroll into an area that only has locked content, which may
    // shrink once it is unlocked, so that it is out of the viewport and locked
    // again. A new anchor is found while the element is still unlocked, so that
    // whatever the user sees stays in its place.
    ScrollAnchor::ClearAnchorsAround(*box);
  }
}

void DisplayLockContext::Unlock() {
  DCHECK(is_locked_);
  is_locked_ = false;
  had_layout_since_last_unlock_ = false;
  if (!ConnectedToView()) {
    return;
  }
  InvalidateStyle();
  ScheduleStateChangeEventIfNeeded();
}

void DisplayLockContext::InvalidateStyle() {
  if (is_styling_) {
    return;
  }
  if (StyleEngine* const style_engine = GetDocument().GetStyleEngine()) {
    style_engine->DidChange(*element_, StyleReach::kElement);
    RunStyleChangeCallbacks();
  }
}

void DisplayLockContext::ScheduleAnimation() {
  if (ConnectedToView()) {
    GetDocument().RequestLayoutInFrame(LayoutReason::kDisplayLocks);
  }
}

void DisplayLockContext::CommitForActivation() {
  DCHECK(ConnectedToView());
  DCHECK(is_locked_);
  // What activates it (can) scroll content into view. However, if the position
  // of the target is outside of the bounds that would cause the auto-context to
  // unlock, then we can scroll into wrong content while the context remains
  // lock. To avoid this, unlock it until the next lifecycle. If the scroll is
  // successful, then we will gain visibility anyway so the context will be
  // unlocked for other reasons.
  //
  // Note that because the visibility is only determined at the _end_ of the
  // next frame, we need to ensure that we stay unlocked for two frames.
  SetKeepUnlockedUntilLifecycleCount(2);
}

void DisplayLockContext::SetKeepUnlockedUntilLifecycleCount(int count) {
  DCHECK_GT(count, 0);
  keep_unlocked_count_ = std::max(keep_unlocked_count_, count);
  SetRenderAffectingState(
      RenderAffectingState::kAutoStateUnlockedUntilLifecycle, true);
  ScheduleAnimation();
}

void DisplayLockContext::NotifyIsIntersectingViewport() {
  had_any_viewport_intersection_notifications_ = true;
  // If we are now intersecting, then we are definitely not nested in a locked
  // subtree and we don't need to lock as a result.
  needs_deferred_not_intersecting_signal_ = false;
  // If we're not connected, then there is no need to change any state.
  // This could be the case if we were disconnected while a viewport
  // intersection notification was pending.
  if (ConnectedToView()) {
    SetRenderAffectingState(RenderAffectingState::kIntersectsViewport, true);
  }
}

void DisplayLockContext::NotifyIsNotIntersectingViewport() {
  had_any_viewport_intersection_notifications_ = true;
  if (is_locked_) {
    DCHECK(!needs_deferred_not_intersecting_signal_);
    return;
  }
  // We might have been disconnected while the intersection observation
  // notification was pending.
  if (!ConnectedToView()) {
    needs_deferred_not_intersecting_signal_ = false;
    return;
  }

  // There are two situations we need to consider here:
  // 1. We are off-screen but not nested in any other lock. This means we should
  //    re-lock (also verify that the reason we're in this state is that we're
  //    activated).
  // 2. We are in a nested locked context. This means we don't actually know
  //    whether we should lock or not. In order to avoid needless dirty of the
  //    layout and style trees up to the nested context, we remain unlocked.
  //    However, we also need to ensure that we relock if we become unnested.
  //    So, we simply delay this check to the next frame, which will call this
  //    function again and so we can perform the check again.
  needs_deferred_not_intersecting_signal_ =
      DisplayLockDocumentState::IsInSkippedContents(*element_);
  if (!needs_deferred_not_intersecting_signal_) {
    SetRenderAffectingState(RenderAffectingState::kIntersectsViewport, false);
  }
}

void DisplayLockContext::WillStartLifecycleUpdate() {
  DCHECK(NeedsLifecycleNotifications());
  // We might have delayed processing intersection observation update (signal
  // that we were not intersecting) because this context was nested in another
  // locked context. At the start of the lifecycle, we should check whether
  // that is still true. In other words, this call will check if we're still
  // nested. If we are, we won't do anything. If we're not, then we will lock
  // this context.
  if (needs_deferred_not_intersecting_signal_) {
    NotifyIsNotIntersectingViewport();
  }

  // If we're keeping this context unlocked, update the values.
  if (keep_unlocked_count_ > 0) {
    if (--keep_unlocked_count_ > 0) {
      ScheduleAnimation();
    } else {
      SetRenderAffectingState(
          RenderAffectingState::kAutoStateUnlockedUntilLifecycle, false);
    }
  }

  if (std::exchange(has_pending_subtree_checks_, false)) {
    DetermineIfSubtreeHasTopLayerElement();
    DetermineIfSubtreeHasFocus();
    DetermineIfSubtreeHasSelection();
  }

  if (std::exchange(has_pending_clear_has_top_layer_, false)) {
    SetRenderAffectingState(RenderAffectingState::kSubtreeHasTopLayerElement,
                            false);
  }
}

void DisplayLockContext::ElementConnected() {
  // Blink cannot walk the flat tree here, and defers the state check until the
  // beginning of the next frame.
  has_pending_subtree_checks_ = true;
  ScheduleAnimation();
}

void DisplayLockContext::ElementDisconnected() {
  if (RemembersSize()) {
    GetDocumentState().NotifyElementWithRememberedSizeDisconnected(*element_);
  }
  // We remove the style when disconnecting an element, so we should also unlock
  // the context.
  DidLoseStyle();
}

void DisplayLockContext::DidMoveToNewDocument(Document& old_document) {
  if (DisplayLockDocumentState* const old_state =
          old_document.GetDisplayLockDocumentState()) {
    old_state->RemoveDisplayLockContext(*this);
    old_state->UnobserveForIntrinsicSize(*element_);
  }
  GetDocumentState().AddDisplayLockContext(*this);
  if (is_observed_) {
    last_threshold_index_.reset();
    GetDocumentState().DidStartObservingViewport();
  }
  DetermineIfSubtreeHasFocus();
  DetermineIfSubtreeHasSelection();
  DetermineIfSubtreeHasTopLayerElement();
}

void DisplayLockContext::NotifySubtreeLostFocus() {
  SetRenderAffectingState(RenderAffectingState::kSubtreeHasFocus, false);
}

void DisplayLockContext::NotifySubtreeGainedFocus() {
  SetRenderAffectingState(RenderAffectingState::kSubtreeHasFocus, true);
}

void DisplayLockContext::DetermineIfSubtreeHasFocus() {
  SetRenderAffectingState(
      RenderAffectingState::kSubtreeHasFocus,
      ConnectedToView() && IsInclusiveFlatTreeDescendantOf(
                               GetDocument().FocusedElement(), *element_));
}

void DisplayLockContext::NotifySubtreeGainedSelection() {
  SetRenderAffectingState(RenderAffectingState::kSubtreeHasSelection, true);
}

void DisplayLockContext::NotifySubtreeLostSelection() {
  SetRenderAffectingState(RenderAffectingState::kSubtreeHasSelection, false);
}

void DisplayLockContext::DetermineIfSubtreeHasSelection() {
  const FrameSelection* const selection =
      ConnectedToView() ? GetDocument().ExistingFrameSelection() : nullptr;
  bool subtree_has_selection = false;
  if (selection) {
    const EphemeralRangeInFlatTree range =
        DisplayLockDocumentState::RangeInFlatTree(
            selection->GetSelectionInDomTree());
    const Node* const past_last =
        range.IsNull() ? nullptr
                       : range.EndPosition().NodeAsRangePastLastNode();
    const Node* node =
        range.IsNull() ? nullptr : range.StartPosition().NodeAsRangeFirstNode();
    for (; node && node != past_last && !subtree_has_selection;
         node = FlatTreeNext(*node)) {
      subtree_has_selection = IsInclusiveFlatTreeDescendantOf(node, *element_);
    }
  }
  SetRenderAffectingState(RenderAffectingState::kSubtreeHasSelection,
                          subtree_has_selection);
}

void DisplayLockContext::DetermineIfSubtreeHasTopLayerElement() {
  if (!ConnectedToView()) {
    return;
  }
  ClearHasTopLayerElement();
  const HeapVector<Element>& top_layer = GetDocument().TopLayerElements();
  for (size_t i = 0; i < top_layer.size(); ++i) {
    if (IsInclusiveFlatTreeDescendantOf(top_layer[i], *element_)) {
      NotifyHasTopLayerElement();
      return;
    }
  }
}

void DisplayLockContext::ClearHasTopLayerElement() {
  // Note that this is asynchronous because it can happen during a layout detach
  // which is a bad time to relock a content-visibility auto element (since it
  // causes us to potentially access layout objects which are in a state of
  // being destroyed). Nothing changes for one without any.
  if (render_affecting_state_.Has(
          RenderAffectingState::kSubtreeHasTopLayerElement)) {
    has_pending_clear_has_top_layer_ = true;
    ScheduleAnimation();
  }
}

void DisplayLockContext::NotifyHasTopLayerElement() {
  has_pending_clear_has_top_layer_ = false;
  SetRenderAffectingState(RenderAffectingState::kSubtreeHasTopLayerElement,
                          true);
}

void DisplayLockContext::AddPlacedByAnchor(Element& positioned) {
  placed_by_anchors_.insert(&positioned);
}

void DisplayLockContext::RemovePlacedByAnchor(const Element& positioned) {
  placed_by_anchors_.erase(&positioned);
}

void DisplayLockContext::UpdateDescendantIsAnchorTarget() {
  // DescendantIsAnchorTargetFromOutsideDisplayLock().
  bool is_target = false;
  for (size_t i = 0; i < placed_by_anchors_.size() && !is_target; ++i) {
    const Element* const positioned = placed_by_anchors_[i];
    const LayoutObject* const box =
        positioned ? positioned->GetLayoutObject() : nullptr;
    is_target = box && box->IsOutOfFlowPositioned();
  }
  if (render_affecting_state_.Has(
          RenderAffectingState::kDescendantIsAnchorTarget) != is_target) {
    SetRenderAffectingState(RenderAffectingState::kDescendantIsAnchorTarget,
                            is_target);
  }
}

void DisplayLockContext::SetDescendantIsViewTransitionElement(
    bool is_participant) {
  SetRenderAffectingState(
      RenderAffectingState::kDescendantIsViewTransitionElement, is_participant);
}

void DisplayLockContext::SetRenderAffectingState(RenderAffectingState state,
                                                 bool new_flag) {
  // If we are changing state due to disappeared anchors, we're in a post-layout
  // state and therefore can't dirty style. Wait until the next lifecycle
  // starts.
  if (state == RenderAffectingState::kDescendantIsAnchorTarget && !new_flag) {
    SetKeepUnlockedUntilLifecycleCount(1);
  }
  render_affecting_state_.PutOrRemove(state, new_flag);
  NotifyRenderAffectingStateChanged();
}

void DisplayLockContext::NotifyRenderAffectingStateChanged() {
  // We should be locked if the lock has been requested, and none of the other
  // states is there: viewport is not intersecting, subtree doesn't have focus,
  // and subtree doesn't have selection, etc.
  const bool should_be_locked =
      render_affecting_state_ ==
      RenderAffectingStates{RenderAffectingState::kLockRequested};
  if (should_be_locked && !is_locked_) {
    Lock();
  } else if (!should_be_locked && is_locked_) {
    Unlock();
  }
}

void DisplayLockContext::ForgetSizes() {
  last_remembered_inline_size_.reset();
  last_remembered_block_size_.reset();
}

void DisplayLockContext::LastRememberedSizeChanged(LayoutUnit inline_size,
                                                   LayoutUnit block_size) {
  const ComputedStyle* const style = element_->LastComputedStyle().get();
  if (!style || GivesNoBox(*style)) {
    return;
  }
  if (RemembersBlockSize(*style)) {
    last_remembered_block_size_ = block_size;
  }
  if (RemembersInlineSize(*style)) {
    last_remembered_inline_size_ = inline_size;
  }
}

void DisplayLockContext::ScheduleStateChangeEventIfNeeded() {
  if (!is_auto_ || state_change_task_pending_) {
    return;
  }
  state_change_task_pending_ = true;
  PostWindowTask(GetDocument().DefaultView(), TaskType::kMiscPlatformAPI,
                 base::BindOnce(
                     [](const cppgc::Persistent<DisplayLockContext>& context) {
                       context->DispatchStateChangeEventIfNeeded();
                     },
                     cppgc::Persistent<DisplayLockContext>(this)));
}

void DisplayLockContext::DispatchStateChangeEventIfNeeded() {
  DCHECK(state_change_task_pending_);
  state_change_task_pending_ = false;
  // If we're not connected to view, reset the state that we reported so that we
  // can report it again on insertion.
  if (!ConnectedToView()) {
    last_notified_skipped_state_.reset();
    return;
  }
  if (last_notified_skipped_state_ != is_locked_) {
    last_notified_skipped_state_ = is_locked_;
    element_->DispatchEvent(
        ContentVisibilityAutoStateChangeEvent::CreateTrusted(is_locked_));
  }
}

}  // namespace mitto
