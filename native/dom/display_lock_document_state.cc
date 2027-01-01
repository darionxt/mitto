// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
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
//
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_document_state.cc
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_utilities.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/editing/frame_selection.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc

#include "mitto/dom/display_lock_document_state.h"

#include <stddef.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/display_lock_context.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_places.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/intersection_geometry.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/dom/position.h"
#include "mitto/dom/resize_observer.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// How far from the viewport an element is still near it, in parts of the
// viewport's size, so that its contents are there before it comes in.
constexpr float kViewportMarginPercentage = 150.f;

// The contexts of a walk through nodes, each once, in the order of the walk.
class ContextsAround {
  CPPGC_STACK_ALLOCATED();

 public:
  void Add(const Node& node) {
    for (const Node* ancestor = &node; ancestor;
         ancestor = ancestor->FlatTreeParent()) {
      DisplayLockContext* const context =
          ancestor->IsElementNode()
              ? static_cast<const Element*>(ancestor)->GetDisplayLockContext()
              : nullptr;
      if (!context) {
        continue;
      }
      if (!found_.insert(context).second) {
        // Those around it have been added with it.
        return;
      }
      contexts_.push_back(context);
    }
  }

  bool Contains(const DisplayLockContext& context) const {
    return found_.contains(&context);
  }
  const HeapVector<DisplayLockContext>& Contexts() const { return contexts_; }

 private:
  absl::flat_hash_set<const DisplayLockContext*> found_;
  HeapVector<DisplayLockContext> contexts_;
};

template <typename Function>
void ForEachNodeIn(const EphemeralRangeInFlatTree& range, Function function) {
  if (range.IsNull()) {
    return;
  }
  const Node* const past_last = range.EndPosition().NodeAsRangePastLastNode();
  for (const Node* node = range.StartPosition().NodeAsRangeFirstNode();
       node && node != past_last; node = FlatTreeNext(*node)) {
    function(*node);
  }
}

}  // namespace

DisplayLockDocumentState::Notice::Notice() = default;
DisplayLockDocumentState::Notice::Notice(const Notice&) = default;
DisplayLockDocumentState::Notice& DisplayLockDocumentState::Notice::operator=(
    const Notice&) = default;
DisplayLockDocumentState::Notice::~Notice() = default;

void DisplayLockDocumentState::Notice::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(context);
}

DisplayLockDocumentState::DisplayLockDocumentState(Document& document)
    : document_(&document) {}

DisplayLockDocumentState::~DisplayLockDocumentState() = default;

void DisplayLockDocumentState::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(contexts_);
  visitor->Trace(found_);
  visitor->Trace(waiting_);
  visitor->Trace(intrinsic_size_observer_);
  visitor->Trace(disconnected_elements_with_remembered_size_);
}

void DisplayLockDocumentState::AddDisplayLockContext(
    DisplayLockContext& context) {
  contexts_.insert(&context);
}

void DisplayLockDocumentState::RemoveDisplayLockContext(
    DisplayLockContext& context) {
  contexts_.erase(&context);
}

bool DisplayLockDocumentState::IsObservingViewport() const {
  for (size_t i = 0; i < contexts_.size(); ++i) {
    if (contexts_[i] && contexts_[i]->IsObserved()) {
      return true;
    }
  }
  return false;
}

void DisplayLockDocumentState::DidStartObservingViewport() {
  // A change of a document around it, or a scroll there, moves it too.
  Document* document = document_.Get();
  while (document) {
    document->RequestLayoutAtNextChange(LayoutReason::kIntersectionObservers);
    const Frame* const frame = document->GetFrame();
    const HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
    document = owner ? &owner->GetDocument() : nullptr;
  }
}

// static
bool DisplayLockDocumentState::RunPostLayoutIntersectionObserverSteps(
    const HeapValueVector<cppgc::Member<DisplayLockDocumentState>>& states) {
  {
    PaintProperties paint_properties;
    InkOverflow ink_overflow;
    FramePlaces places(ink_overflow, paint_properties);
    for (const cppgc::Member<DisplayLockDocumentState>& state : states) {
      state->ComputeIntersections(places);
    }
  }
  bool needs_more_lifecycle_steps = false;
  for (const cppgc::Member<DisplayLockDocumentState>& state : states) {
    needs_more_lifecycle_steps |= state->DeliverIntersections();
  }
  return needs_more_lifecycle_steps;
}

void DisplayLockDocumentState::ComputeIntersections(FramePlaces& places) {
  const Window* const window = document_->DefaultView();
  if (!window) {
    return;
  }
  // As for a page's observers, the margin counts only for a document that may
  // know where the outermost viewport is.
  std::vector<Length> target_margin;
  if (window->CanAccessTop()) {
    target_margin.assign(4, Length::Percent(kViewportMarginPercentage));
  }
  const std::vector<Length> no_margin;
  // Any part of it counts, an edge too.
  const std::vector<float> thresholds = {std::numeric_limits<float>::min()};
  std::optional<IntersectionGeometry::RootGeometry> root_geometry;
  for (DisplayLockContext* const context : contexts_.ToVector()) {
    if (!context || !context->IsObserved()) {
      continue;
    }
    const IntersectionGeometry geometry(
        /*root=*/nullptr, context->GetElement(), /*root_margin=*/no_margin,
        thresholds, target_margin, /*scroll_margin=*/no_margin,
        {IntersectionGeometry::Flag::kRespectFilters,
         // Paint containment requires using the overflow clip edge. To do
         // otherwise results in overflow-clip-margin not being painted in
         // certain scenarios.
         IntersectionGeometry::Flag::kUseOverflowClipEdge},
        root_geometry, places);
    if (context->LastThresholdIndex() == geometry.ThresholdIndex()) {
      continue;
    }
    context->SetLastThresholdIndex(geometry.ThresholdIndex());
    Notice notice;
    notice.context = context;
    notice.is_intersecting = geometry.IsIntersecting();
    found_.push_back(notice);
  }
}

bool DisplayLockDocumentState::DeliverIntersections() {
  bool has_changed = false;
  bool had_asynchronous_notifications = false;
  for (const Notice& notice : std::exchange(found_, {})) {
    DisplayLockContext* const context = notice.context.Get();
    if (!context) {
      continue;
    }
    if (context->HadAnyViewportIntersectionNotifications()) {
      waiting_.push_back(notice);
      had_asynchronous_notifications = true;
      continue;
    }
    const bool was_locked = context->IsLocked();
    if (notice.is_intersecting) {
      context->NotifyIsIntersectingViewport();
    } else {
      context->NotifyIsNotIntersectingViewport();
    }
    has_changed |= context->IsLocked() != was_locked;
  }

  // If we had any asynchronous notifications, they would be delivered before
  // the next lifecycle. Ensure to schedule a frame so that this process
  // happens, by a task, as this one is still being made.
  if (had_asynchronous_notifications) {
    PostWindowTask(
        document_->DefaultView(), TaskType::kInternalFrameLifecycleControl,
        base::BindOnce(
            [](const cppgc::WeakPersistent<Document>& document) {
              if (document) {
                document->RequestLayoutInFrame(LayoutReason::kDisplayLocks);
              }
            },
            cppgc::WeakPersistent<Document>(document_.Get())));
  }
  return has_changed;
}

void DisplayLockDocumentState::WillStartLifecycleUpdate() {
  for (DisplayLockContext* const context : contexts_.ToVector()) {
    if (context && context->NeedsLifecycleNotifications()) {
      context->WillStartLifecycleUpdate();
    }
  }
  for (const Notice& notice : std::exchange(waiting_, {})) {
    DisplayLockContext* const context = notice.context.Get();
    if (!context) {
      continue;
    }
    if (notice.is_intersecting) {
      context->NotifyIsIntersectingViewport();
    } else {
      context->NotifyIsNotIntersectingViewport();
    }
  }
}

void DisplayLockDocumentState::DidFinishLayout() {
  if (!has_locks_of_anchors_) {
    return;
  }
  for (DisplayLockContext* const context : contexts_.ToVector()) {
    if (context) {
      context->UpdateDescendantIsAnchorTarget();
    }
  }
}

void DisplayLockDocumentState::RequestFrameIfNeeded() {
  bool needs_frame = false;
  for (size_t i = 0; i < contexts_.size() && !needs_frame; ++i) {
    needs_frame = contexts_[i] && contexts_[i]->AwaitsLifecycleUpdate();
  }
  if (needs_frame) {
    document_->RequestLayoutInFrame(LayoutReason::kDisplayLocks);
  }
}

void DisplayLockDocumentState::DidLayout() {
  for (size_t i = 0; i < contexts_.size(); ++i) {
    if (contexts_[i]) {
      contexts_[i]->DidLayout();
    }
  }
}

// static
bool DisplayLockDocumentState::IsInSkippedContents(Element& element) {
  for (const Element* ancestor = element.FlatTreeParentElement(); ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    const DisplayLockContext* const context = ancestor->GetDisplayLockContext();
    if (context && context->IsLocked()) {
      return true;
    }
    // One with `auto` goes by its lock, which its style follows only with the
    // next update.
    const ComputedStyle* const style = ancestor->BoxStyle();
    if (style && style->ContentVisibility() == EContentVisibility::kHidden &&
        MaySkipContents(*ancestor, *style)) {
      return true;
    }
  }
  return false;
}

void DisplayLockDocumentState::DidUpdateStyles() {
  for (DisplayLockContext* const context : contexts_.ToVector()) {
    if (!context || context->GetElement().BoxStyle() ||
        !context->GetElement().IsConnected() ||
        WasHiddenByAncestor(context->GetElement(), kPseudoIdNone)) {
      // What is in skipped contents keeps the style that it had in Blink.
      continue;
    }
    context->DidLoseStyle();
  }
}

ResizeObserver* DisplayLockDocumentState::EnsureIntrinsicSizeObserver() {
  if (!intrinsic_size_observer_) {
    if (Window* const window = document_->DefaultView()) {
      // IntrinsicSizeResizeObserverDelegate::OnResize().
      intrinsic_size_observer_ = ResizeObserver::CreateBeforeOthers(
          *window,
          base::BindRepeating([](Element& target, const LogicalSize& size) {
            if (DisplayLockContext* const context =
                    target.GetDisplayLockContext()) {
              context->LastRememberedSizeChanged(size.inline_size,
                                                 size.block_size);
            }
          }),
          ResizeObserver::InlineBoxes::kSkip);
    }
  }
  return intrinsic_size_observer_.Get();
}

void DisplayLockDocumentState::ObserveForIntrinsicSize(Element& element) {
  if (ResizeObserver* const observer = EnsureIntrinsicSizeObserver()) {
    observer->Observe(&element);
  }
}

void DisplayLockDocumentState::UnobserveForIntrinsicSize(Element& element) {
  if (intrinsic_size_observer_) {
    intrinsic_size_observer_->Unobserve(&element);
  }
}

void DisplayLockDocumentState::NotifyElementWithRememberedSizeDisconnected(
    Element& element) {
  disconnected_elements_with_remembered_size_.PushBackInPlaceOfGone(&element);
}

void DisplayLockDocumentState::ForgetSizesOfDisconnectedElements() {
  if (disconnected_elements_with_remembered_size_.empty()) {
    return;
  }
  for (Element* const element :
       disconnected_elements_with_remembered_size_.ToVector()) {
    DisplayLockContext* const context = element && !element->IsConnected()
                                            ? element->GetDisplayLockContext()
                                            : nullptr;
    if (context) {
      context->ForgetSizes();
    }
  }
  disconnected_elements_with_remembered_size_.clear();
}

void DisplayLockDocumentState::ElementLostFocus(Element& element) {
  ContextsAround around;
  around.Add(element);
  for (size_t i = 0; i < around.Contexts().size(); ++i) {
    around.Contexts()[i]->NotifySubtreeLostFocus();
  }
}

void DisplayLockDocumentState::ElementGainedFocus(Element& element) {
  ContextsAround around;
  around.Add(element);
  for (size_t i = 0; i < around.Contexts().size(); ++i) {
    around.Contexts()[i]->NotifySubtreeGainedFocus();
  }
}

// static
EphemeralRangeInFlatTree DisplayLockDocumentState::RangeInFlatTree(
    const SelectionInDomTree& selection) {
  const EphemeralRange range = selection.ComputeRange();
  const PositionInFlatTree start = ToPositionInFlatTree(range.StartPosition());
  const PositionInFlatTree end = ToPositionInFlatTree(range.EndPosition());
  if (start.IsNull() || end.IsNull()) {
    return EphemeralRangeInFlatTree();
  }
  return ComparePositions(start, end) <= 0
             ? EphemeralRangeInFlatTree(start, end)
             : EphemeralRangeInFlatTree(end, start);
}

void DisplayLockDocumentState::SelectionChanged(
    const SelectionInDomTree& old_selection,
    const SelectionInDomTree& new_selection) {
  if (contexts_.empty()) {
    return;
  }
  // The old selection might not be valid, and thus not iterable. If that's the
  // case, notify that all selection was removed and use an empty range as the
  // old selection.
  EphemeralRangeInFlatTree old_range;
  if (old_selection.anchor.IsValidFor(*document_) &&
      old_selection.focus.IsValidFor(*document_)) {
    old_range = RangeInFlatTree(old_selection);
  } else {
    for (DisplayLockContext* const context : contexts_.ToVector()) {
      if (context) {
        context->NotifySubtreeLostSelection();
      }
    }
  }

  const EphemeralRangeInFlatTree new_range = RangeInFlatTree(new_selection);
  absl::flat_hash_set<const Node*> new_nodes;
  ForEachNodeIn(new_range,
                [&new_nodes](const Node& node) { new_nodes.insert(&node); });
  ContextsAround lost;
  ForEachNodeIn(old_range, [&](const Node& node) {
    if (!new_nodes.erase(&node)) {
      lost.Add(node);
    }
  });
  ContextsAround gained;
  ForEachNodeIn(new_range, [&](const Node& node) {
    if (new_nodes.contains(&node)) {
      gained.Add(node);
    }
  });
  // As in Blink, one that lost some of its nodes and gained none has lost the
  // selection, though it may hold others still.
  for (size_t i = 0; i < lost.Contexts().size(); ++i) {
    if (!gained.Contains(*lost.Contexts()[i])) {
      lost.Contexts()[i]->NotifySubtreeLostSelection();
    }
  }
  for (size_t i = 0; i < gained.Contexts().size(); ++i) {
    if (!lost.Contains(*gained.Contexts()[i])) {
      gained.Contexts()[i]->NotifySubtreeGainedSelection();
    }
  }
}

void DisplayLockDocumentState::ElementAddedToTopLayer(Element& element) {
  // Its box goes with the next update of the styles, if something around it
  // still skips its contents then: see BoxTree::DidUpdateStyle().
  if (DisplayLockContext* const context = element.GetDisplayLockContext()) {
    context->NotifyHasTopLayerElement();
  }
  MarkAncestorContextsHaveTopLayerElement(element);
}

void DisplayLockDocumentState::DidChangeViewTransitionElements() {
  if (contexts_.empty()) {
    return;
  }
  ContextsAround around;
  if (const DocumentViewTransitions* const transitions =
          document_->GetViewTransitions()) {
    for (const cppgc::Member<Element>& element :
         transitions->DocumentParticipants()) {
      // One that takes part itself keeps its contents skipped.
      if (const Node* const parent = element->FlatTreeParent()) {
        around.Add(*parent);
      }
    }
  }
  for (DisplayLockContext* const context : contexts_.ToVector()) {
    if (context) {
      context->SetDescendantIsViewTransitionElement(around.Contains(*context));
    }
  }
}

void DisplayLockDocumentState::ElementRemovedFromTopLayer() {
  for (DisplayLockContext* const context : contexts_.ToVector()) {
    if (context) {
      context->ClearHasTopLayerElement();
    }
  }
  // All elements that are still in the top layer. In Blink the ::backdrop of
  // each is there too, and what is around that begins with the element itself.
  // One without a style yet gets its backdrop with it.
  const HeapVector<Element>& top_layer = document_->TopLayerElements();
  for (size_t i = 0; i < top_layer.size(); ++i) {
    Element& element = *top_layer[i];
    DisplayLockContext* const context = element.GetDisplayLockContext();
    if (context &&
        (!element.BoxStyle() || element.GetPseudoElement(kPseudoIdBackdrop))) {
      context->NotifyHasTopLayerElement();
    }
    MarkAncestorContextsHaveTopLayerElement(element);
  }
}

void DisplayLockDocumentState::MarkAncestorContextsHaveTopLayerElement(
    Element& element) {
  for (Element* ancestor = element.FlatTreeParentElement(); ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    if (DisplayLockContext* const context = ancestor->GetDisplayLockContext()) {
      context->NotifyHasTopLayerElement();
    }
  }
}

void DisplayLockDocumentState::ActivateDisplayLocksAround(Element& element) {
  HeapVector<DisplayLockContext> contexts;
  for (Element* ancestor = &element; ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    const ComputedStyle* const style = ancestor->BoxStyle();
    if (style && style->ContentVisibility() == EContentVisibility::kHidden &&
        HidesContent(*ancestor, *style)) {
      // If we find a non-activatable locked ancestor, then we shouldn't
      // activate anything.
      return;
    }
    DisplayLockContext* const context = ancestor->GetDisplayLockContext();
    if (context && context->IsLocked()) {
      contexts.push_back(context);
    }
  }
  for (size_t i = 0; i < contexts.size(); ++i) {
    contexts[i]->CommitForActivation();
  }
}

void DisplayLockDocumentState::SetLocksOfAnchors(
    Element& positioned,
    const HeapValueVector<cppgc::Member<Element>>& elements_with_lock) {
  const OutOfFlowData* const last = positioned.GetOutOfFlowData();
  if (last ? last->HasSameLocksOfAnchors(elements_with_lock)
           : elements_with_lock.empty()) {
    return;
  }
  has_locks_of_anchors_ = true;
  ForgetLocksOfAnchors(positioned);
  positioned.EnsureOutOfFlowData().SetElementsWithLockOfAnchors(
      elements_with_lock);
  for (const cppgc::Member<Element>& element : elements_with_lock) {
    element->GetDisplayLockContext()->AddPlacedByAnchor(positioned);
  }
}

// static
void DisplayLockDocumentState::ForgetLocksOfAnchors(Element& positioned) {
  OutOfFlowData* const data = positioned.GetOutOfFlowData();
  if (!data) {
    return;
  }
  const WeakHeapVector<Element>& elements = data->ElementsWithLockOfAnchors();
  for (size_t i = 0; i < elements.size(); ++i) {
    if (Element* const element = elements[i]) {
      element->GetDisplayLockContext()->RemovePlacedByAnchor(positioned);
    }
  }
  data->SetElementsWithLockOfAnchors({});
}

}  // namespace mitto
