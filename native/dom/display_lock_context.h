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
// Whether an element of `content-visibility: auto` skips its contents, which it
// does while nobody can see them and nothing in there is of use to the user,
// and the last size that an element remembers for `contain-intrinsic-size:
// auto`. An element without either has no context.
//
// Blink has one for `content-visibility: hidden` too, which always skips its
// contents: here its style says so by itself, see HidesContent().
//
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_context.h
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_context.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc

#ifndef MITTO_DOM_DISPLAY_LOCK_CONTEXT_H_
#define MITTO_DOM_DISPLAY_LOCK_CONTEXT_H_

#include <stddef.h>

#include <optional>

#include "base/containers/enum_set.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class ComputedStyle;
class DisplayLockDocumentState;
class Document;
class Element;

class DisplayLockContext final
    : public cppgc::GarbageCollected<DisplayLockContext> {
 public:
  // The rest of Element::RecalcOwnStyle() once `element` has the style `style`,
  // which has yet to be stored: gives it, or a copy that says that the element
  // skips its contents. The element gets a context if it needs one.
  static scoped_refptr<const ComputedStyle> DidStyle(
      Element& element,
      scoped_refptr<const ComputedStyle> style);

  explicit DisplayLockContext(Element& element);
  DisplayLockContext(const DisplayLockContext&) = delete;
  DisplayLockContext& operator=(const DisplayLockContext&) = delete;
  ~DisplayLockContext();

  void Trace(cppgc::Visitor* visitor) const;

  Element& GetElement() const { return *element_; }
  // Whether the element skips its contents.
  bool IsLocked() const { return is_locked_; }
  bool IsAuto() const { return is_auto_; }

  // The element, or something that it is in, has `display: none`, or it is not
  // in the flat tree.
  void DidLoseStyle();

  // Element::InsertedInto() and RemovedFrom(), if the element comes into a
  // document or leaves it, and DidMoveToNewDocument().
  void ElementConnected();
  void ElementDisconnected();
  void DidMoveToNewDocument(Document& old_document);

  // What its document's DisplayLockDocumentState calls.
  //
  // Whether the element is one whose place in the viewport counts.
  bool IsObserved() const { return is_observed_; }
  // The number of the threshold that it was at last, of two, or nullopt before
  // it has been looked at.
  const std::optional<size_t>& LastThresholdIndex() const {
    return last_threshold_index_;
  }
  void SetLastThresholdIndex(size_t index) { last_threshold_index_ = index; }
  // Before the first of them, its notice counts at once.
  bool HadAnyViewportIntersectionNotifications() const {
    return had_any_viewport_intersection_notifications_;
  }
  void NotifyIsIntersectingViewport();
  void NotifyIsNotIntersectingViewport();
  // At the start of the lifecycle of each frame, for one that waits for it.
  bool NeedsLifecycleNotifications() const;
  // Whether it needs a frame for that, and not only the next that comes.
  bool AwaitsLifecycleUpdate() const;
  void WillStartLifecycleUpdate();

  void NotifySubtreeGainedFocus();
  void NotifySubtreeLostFocus();
  void NotifySubtreeGainedSelection();
  void NotifySubtreeLostSelection();
  void NotifyHasTopLayerElement();
  void ClearHasTopLayerElement();
  // The last layout placed `positioned`, which is out of the element, by
  // something in the element.
  void AddPlacedByAnchor(Element& positioned);
  void RemovePlacedByAnchor(const Element& positioned);
  // Once a frame has laid out, whether it still does so for any.
  void UpdateDescendantIsAnchorTarget();

  // Whether something in the element takes part in a view transition of the
  // document.
  void SetDescendantIsViewTransitionElement(bool is_participant);

  // DidLayoutChildren(), after any layout of the document.
  void DidLayout() { had_layout_since_last_unlock_ |= !is_locked_; }
  // DisplayLockUtilities::IsAutoWithoutLayout(): whether the element shows its
  // contents, but has yet to lay them out.
  bool IsAutoWithoutLayout() const {
    return !is_locked_ && is_auto_ && !had_layout_since_last_unlock_;
  }

  // Element::ActivateDisplayLockIfNeeded(), for one that is locked: something
  // scrolls to what is in the element, or clicks it, so that it shows its
  // contents until it is found to be in the viewport.
  void CommitForActivation();

  // Element::LastRememberedInlineSize() and LastRememberedBlockSize(), in CSS
  // pixels.
  const std::optional<LayoutUnit>& LastRememberedInlineSize() const {
    return last_remembered_inline_size_;
  }
  const std::optional<LayoutUnit>& LastRememberedBlockSize() const {
    return last_remembered_block_size_;
  }
  bool RemembersSize() const {
    return last_remembered_inline_size_ || last_remembered_block_size_;
  }
  void ForgetSizes();
  void ForgetInlineSize() { last_remembered_inline_size_.reset(); }
  void ForgetBlockSize() { last_remembered_block_size_.reset(); }
  // SetLastRememberedInlineSize() and SetLastRememberedBlockSize().
  void SetLastRememberedSizes(LayoutUnit inline_size, LayoutUnit block_size) {
    last_remembered_inline_size_ = inline_size;
    last_remembered_block_size_ = block_size;
  }
  // Element::LastRememberedSizeChanged(): a side counts if its
  // `contain-intrinsic-size` has `auto`.
  void LastRememberedSizeChanged(LayoutUnit inline_size, LayoutUnit block_size);

 private:
  // What decides whether the element skips its contents.
  enum class RenderAffectingState {
    kMinValue,
    kLockRequested = kMinValue,
    kIntersectsViewport,
    kSubtreeHasFocus,
    kSubtreeHasSelection,
    kAutoStateUnlockedUntilLifecycle,
    kSubtreeHasTopLayerElement,
    kDescendantIsViewTransitionElement,
    kDescendantIsAnchorTarget,
    kMaxValue = kDescendantIsAnchorTarget,
  };
  using RenderAffectingStates = base::EnumSet<RenderAffectingState>;

  Document& GetDocument() const;
  DisplayLockDocumentState& GetDocumentState() const;
  // Whether the element is in a document that a frame shows.
  bool ConnectedToView() const;

  void SetRequestedState(bool is_auto);
  // Element::ProcessContainIntrinsicSizeChanges(), with the new style.
  void ProcessContainIntrinsicSizeChanges(const ComputedStyle& style);
  void UpdateActivationObservationIfNeeded();

  void SetRenderAffectingState(RenderAffectingState state, bool new_flag);
  void NotifyRenderAffectingStateChanged();
  void SetKeepUnlockedUntilLifecycleCount(int count);
  void Lock();
  void Unlock();
  // Has the next update of the styles make that of the element again, unless
  // one is being made.
  void InvalidateStyle();
  void ScheduleAnimation();

  void ScheduleStateChangeEventIfNeeded();
  // Fires the event, unless the page knows of the state. It runs script.
  void DispatchStateChangeEventIfNeeded();

  void DetermineIfSubtreeHasFocus();
  void DetermineIfSubtreeHasSelection();
  void DetermineIfSubtreeHasTopLayerElement();

  const cppgc::Member<Element> element_;
  // Those of AddPlacedByAnchor().
  WeakHeapSet<Element> placed_by_anchors_;
  RenderAffectingStates render_affecting_state_;
  int keep_unlocked_count_ = 0;
  std::optional<size_t> last_threshold_index_;
  // Whether the event last said that the contents are skipped.
  std::optional<bool> last_notified_skipped_state_;
  std::optional<LayoutUnit> last_remembered_inline_size_;
  std::optional<LayoutUnit> last_remembered_block_size_;
  bool is_auto_ = false;
  bool is_locked_ = false;
  // While the style of the element is made, which must not put it out of date.
  bool is_styling_ = false;
  bool is_observed_ = false;
  bool had_layout_since_last_unlock_ = false;
  bool had_any_viewport_intersection_notifications_ = false;
  // It does not intersect, but it is in the skipped contents of another, so
  // that this is not known.
  bool needs_deferred_not_intersecting_signal_ = false;
  bool has_pending_subtree_checks_ = false;
  bool has_pending_clear_has_top_layer_ = false;
  bool state_change_task_pending_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_DISPLAY_LOCK_CONTEXT_H_
