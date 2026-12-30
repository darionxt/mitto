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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The focus of a document, as Blink's Document has it: the element that has
// it, the focus update steps that move it, and the fixups that take it away
// from an element that is removed or can't have it any more.
//
// The page always has the focus (focus_controller.h), so every move fires its
// events. No EditContext is there to be activated.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/element_fragment_anchor.cc

#include <utility>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/focusgroup.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/range.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/scroll_anchor.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// ElementTraversal::Previous() and Next() of the whole tree: the element
// before or after `node` in tree order, or null.
Element* PreviousElementInTree(const Node& node) {
  for (const Node* current = &node;;) {
    if (Node* const sibling = current->PreviousSibling()) {
      current = sibling;
      while (Node* const last = current->LastChild()) {
        current = last;
      }
    } else {
      current = current->ParentNode();
    }
    if (!current) {
      return nullptr;
    }
    if (current->IsElementNode()) {
      return static_cast<Element*>(const_cast<Node*>(current));
    }
  }
}

Element* NextElementInTree(const Node& node) {
  for (Node* current = node.NextInTree(nullptr); current;
       current = current->NextInTree(nullptr)) {
    if (current->IsElementNode()) {
      return static_cast<Element*>(current);
    }
  }
  return nullptr;
}

// IsInIndeterminateObjectAncestor(): whether `element` is, or is in, an
// object that has yet to decide whether it shows its fallback content.
bool IsInIndeterminateObjectAncestor(const Element& element) {
  if (!element.IsConnected()) {
    return false;
  }
  for (const Element* ancestor = &element; ancestor;
       ancestor = ancestor->ParentOrShadowHostElement()) {
    if (ancestor->HasHTMLTagName(u"object") &&
        !static_cast<const HTMLObjectElement*>(ancestor)->DidFinishLoading()) {
      return true;
    }
  }
  return false;
}

// Node::NotifyPriorityScrollAnchorStatusChanged(): the scrollers that `element`
// is in may have another anchor, as one that a user types in comes first.
void NotifyPriorityScrollAnchorStatusChanged(const Element* element) {
  const Node* node = element;
  while (node && !node->GetLayoutObject()) {
    node = node->FlatTreeParent();
  }
  if (node) {
    ScrollAnchor::ClearAnchorsAround(*node->GetLayoutObject());
  }
}

}  // namespace

Frame* Document::GetFrame() const {
  return window_ && IsCurrentDocumentOfItsWindow() ? window_->GetFrame()
                                                   : nullptr;
}

Element* Document::ActiveElement() const {
  if (Element* const element = AdjustedFocusedElementIn(*this)) {
    return element;
  }
  return Body();
}

Element* Document::AdjustedFocusedElementIn(const Node& root) const {
  Element* element = focused_element_.Get();
  if (!element) {
    if (Frame* const frame = GetFrame()) {
      if (const FocusController* const focus =
              frame->ExistingFocusController()) {
        element = focus->FocusedFrameOwnerElement(*frame);
      }
    }
  }
  // The element itself, or the host in the tree of `root` of the shadow tree
  // that holds it, as EventPath retargets it for the document.
  for (Element* ancestor = element; ancestor;
       ancestor = ancestor->OwnerShadowHost()) {
    if (&ancestor->TreeRoot() == &root) {
      return ancestor;
    }
  }
  return nullptr;
}

bool Document::HasFocus() const {
  Frame* const frame = GetFrame();
  const FocusController* const focus =
      frame ? frame->ExistingFocusController() : nullptr;
  // A page whose frames are all as they were made has its top frame focused.
  if (!focus) {
    return frame && !frame->Parent();
  }
  return focus->IsDocumentFocused(*this);
}

bool Document::SetFocusedElement(Element* new_focused_element,
                                 const FocusParams& params) {
  // clear_focused_element_timer_.Stop().
  ++focus_change_count_;
  clear_focused_element_task_posted_ = false;

  // The element must be in this document. NodeChildRemovalTracker, which
  // marks an element that is being removed, is never made in Chrome 157.
  if (new_focused_element && &new_focused_element->GetDocument() != this) {
    return true;
  }
  // FocusResetEvent is not in Chrome 157, so no focus reset is pending.

  if (focused_element_ == new_focused_element) {
    // The options may be others, though the element is the same.
    focus_options_ = params.options;
    return true;
  }

  bool focus_change_blocked = false;
  Element* const old_focused_element = focused_element_.Get();
  focused_element_ = nullptr;
  focus_options_.reset();

  Element* ancestor = old_focused_element &&
                              old_focused_element->IsConnected() &&
                              new_focused_element
                          ? Element::CommonUserActionAncestor(
                                *old_focused_element, *new_focused_element)
                          : nullptr;

  // A listener that moves the focus as it leaves blocks the move here, and
  // :focus-within leaves the elements that no longer hold it.
  const auto handler_shifted_focus = [&] {
    focus_change_blocked = true;
    new_focused_element = nullptr;
    if (ancestor) {
      Element* const new_ancestor =
          Element::CommonUserActionAncestor(*ancestor, *focused_element_);
      if (new_ancestor != ancestor) {
        ancestor->SetHasFocusWithinUpToAncestor(false, new_ancestor);
      }
    }
  };

  if (old_focused_element) {
    old_focused_element->SetFocused(false, params.type);
    old_focused_element->SetHasFocusWithinUpToAncestor(false, ancestor);
    old_focused_element->UpdateFocusDataOfSnapContainers();
    if (display_lock_document_state_) {
      display_lock_document_state_->ElementLostFocus(*old_focused_element);
    }

    // The page has the focus, so the blur events fire unless the element is
    // being removed with OmitBlurEventOnElementRemoval, which is not in
    // Chrome 157.
    if (params.blur_event_behavior == BlurEventBehavior::kFire) {
      old_focused_element->DispatchBlurEvent(new_focused_element, params.type,
                                             params.source_capabilities);
      if (focused_element_) {
        handler_shifted_focus();
      }
      old_focused_element->DispatchFocusOutEvent(
          u"focusout", new_focused_element, params.source_capabilities);
      old_focused_element->DispatchFocusOutEvent(
          u"DOMFocusOut", new_focused_element, params.source_capabilities);
      if (focused_element_) {
        handler_shifted_focus();
      }
    }
  }

  // Listeners of those events may have moved the new element to another
  // document.
  if (new_focused_element && &new_focused_element->GetDocument() != this) {
    return true;
  }
  if (new_focused_element) {
    UpdateStyleAndLayoutTreeForElement(*new_focused_element);
  }

  // FrameSelection::DidChangeFocus(), after which the appearance of the
  // selection changes: none here.
  const auto shifted = [&] {
    if (focused_element_ == new_focused_element) {
      return false;
    }
    UpdateStyleAndLayoutTree();
    return true;
  };

  if (new_focused_element && new_focused_element->IsFocusable()) {
    // AcceptsEditingFocus() holds for an editing host of a document that a
    // frame shows, which `new_focused_element` is in as it is focusable.
    focused_element_ = new_focused_element;
    focus_options_ = params.options;
    // The frames that follow check that it can still have the focus.
    RequestLayoutAtNextChange(LayoutReason::kFocusedElement);
    SetSequentialFocusNavigationStartingPoint(focused_element_.Get());

    // The last move by the user, not by a script or the Page.
    if (params.type != FocusType::kNone && params.type != FocusType::kScript) {
      SetLastFocusType(params.type);
    }

    focused_element_->SetFocused(true, params.type);
    // That of a frame's element moves the focused frame, which fires events
    // that may remove the element.
    if (!focused_element_) {
      return false;
    }
    focused_element_->SetHasFocusWithinUpToAncestor(true, ancestor);
    focused_element_->UpdateFocusDataOfSnapContainers();
    if (display_lock_document_state_) {
      display_lock_document_state_->ElementGainedFocus(*focused_element_);
    }
    // Its focusgroup remembers it, unless it says nomemory.
    focusgroup::UpdateLastFocused(*focused_element_);
    if (shifted()) {
      return false;
    }
    SetShouldUpdateSelectionAfterLayout(false);
    UpdateStyleAndLayout();
    focused_element_->UpdateSelectionOnFocus(params.selection_behavior,
                                             params.options);

    focused_element_->DispatchFocusEvent(old_focused_element, params.type,
                                         params.source_capabilities);
    if (shifted()) {
      return false;
    }
    focused_element_->DispatchFocusInEvent(u"focusin", old_focused_element,
                                           params.type,
                                           params.source_capabilities);
    if (shifted()) {
      return false;
    }
    focused_element_->DispatchFocusInEvent(u"DOMFocusIn", old_focused_element,
                                           params.type,
                                           params.source_capabilities);
    if (shifted()) {
      return false;
    }
  }

  // NotifyFocusedElementChanged() also tells the accessibility tree and the
  // browser, neither of which a Page has.
  NotifyPriorityScrollAnchorStatusChanged(old_focused_element);
  NotifyPriorityScrollAnchorStatusChanged(focused_element_);
  UpdateStyleAndLayoutTree();
  return !focus_change_blocked;
}

void Document::ClearFocusedElement(BlurEventBehavior blur_event_behavior) {
  FocusParams params(SelectionBehaviorOnFocus::kNone, FocusType::kNone);
  params.blur_event_behavior = blur_event_behavior;
  SetFocusedElement(nullptr, params);
}

bool Document::RemoveFocusedElementOfSubtree(Node& node,
                                             bool among_children_only) {
  if (!node.IsConnected()) {
    return false;
  }
  if (!focused_element_) {
    // ClearFocusWithinOnSubtreeRemoval: an element that matches :focus-within
    // with no element focused stops, and its ancestors with it.
    if (node.IsElementNode()) {
      auto& element = static_cast<Element&>(node);
      if (element.HasFocusWithin()) {
        element.SetHasFocusWithinUpToAncestor(false, nullptr);
      }
    }
    return false;
  }
  if (!node.IsShadowIncludingInclusiveAncestorOf(*focused_element_)) {
    return false;
  }
  const Element* const focused_element =
      AdjustedFocusedElementIn(node.TreeRoot());
  if (!focused_element) {
    return false;
  }
  if ((focused_element != &node &&
       node.IsInclusiveAncestorOf(*focused_element)) ||
      (!among_children_only && focused_element == &node)) {
    // moveBefore() keeps the focus, and the selection follows the node once it
    // is laid out.
    if (StatePreservingAtomicMoveInProgress()) {
      SetShouldUpdateSelectionAfterLayout(true);
      return false;
    }
    // https://html.spec.whatwg.org/C/#node-remove-focus-fixup
    ClearFocusedElement(BlurEventBehavior::kFire);
    return true;
  }
  return false;
}

void Document::ClearFocusedElementIfNeeded() {
  if (clear_focused_element_task_posted_ || !focused_element_ ||
      is_clearing_focused_element_if_needed_) {
    return;
  }
  // UpdateBehavior::kNoneForFocusManagement: the boxes are up to date, as a
  // layout has just run, so the checks that bring them up to date first
  // change nothing, unless they lay out again, which comes back here.
  bool focusable;
  {
    const base::AutoReset<bool> clearing(
        &is_clearing_focused_element_if_needed_, true);
    focusable = focused_element_->IsFocusable();
  }
  if (focusable) {
    return;
  }
  WindowTasks* const tasks = GetTasks();
  if (!tasks) {
    return;
  }
  // A timer of no delay, which SetFocusedElement() stops.
  clear_focused_element_task_posted_ = true;
  tasks->PostTask(
      TaskType::kUserInteraction,
      base::BindOnce(
          [](const cppgc::WeakPersistent<Document>& document,
             uint64_t focus_change_count) {
            if (!document ||
                document->focus_change_count_ != focus_change_count) {
              return;
            }
            document->clear_focused_element_task_posted_ = false;
            document->UpdateStyleAndLayoutTree();
            if (document->focused_element_ &&
                !document->focused_element_->IsFocusable()) {
              document->focused_element_->Blur();
            }
          },
          cppgc::WeakPersistent<Document>(this), focus_change_count_));
}

void Document::SetSequentialFocusNavigationStartingPoint(Node* node) {
  if (!window_) {
    return;
  }
  if (!node || &node->GetDocument() != this) {
    sequential_focus_navigation_starting_point_ = nullptr;
    return;
  }
  if (!sequential_focus_navigation_starting_point_) {
    sequential_focus_navigation_starting_point_ = Range::Create(*this);
  }
  // The nodes that the starting point takes, elements and text of the
  // document, are no doctype, the one node that selectNodeContents()
  // refuses.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  sequential_focus_navigation_starting_point_->SelectNodeContents(
      node, exception_state);
}

void Document::MoveStartingPointOutOf(Node& node) {
  if (!sequential_focus_navigation_starting_point_) {
    return;
  }
  // Sequential navigation goes on from the slot that took the node.
  if (node.IsElementNode() &&
      node.IsShadowIncludingInclusiveAncestorOf(
          *sequential_focus_navigation_starting_point_->StartContainer())) {
    if (HTMLSlotElement* const slot = slot_assignment::FindSlot(node)) {
      SetSequentialFocusNavigationStartingPoint(slot);
    }
  }
  if (sequential_focus_navigation_starting_point_) {
    sequential_focus_navigation_starting_point_
        ->FixUpRemovedNodeAcrossShadowBoundary(node);
  }
}

void Document::MoveStartingPointOutOfChildrenOf(Node& container) {
  if (sequential_focus_navigation_starting_point_) {
    sequential_focus_navigation_starting_point_
        ->FixUpRemovedChildrenAcrossShadowBoundary(container);
  }
}

bool Document::HasSequentialFocusNavigationStartingPoint() const {
  return sequential_focus_navigation_starting_point_;
}

Element* Document::SequentialFocusNavigationStartingPoint(
    FocusType type) const {
  // A scroll marker that has the focus would start from its scroll target:
  // no scroll marker is an element of a Page.
  if (focused_element_) {
    return focused_element_.Get();
  }
  const Range* const range = sequential_focus_navigation_starting_point_.Get();
  if (!range) {
    return nullptr;
  }
  if (!range->Collapsed()) {
    Node* const node = range->StartContainer();
    if (node->IsElementNode()) {
      return static_cast<Element*>(node);
    }
    if (Element* const neighbor = type == FocusType::kForward
                                      ? PreviousElementInTree(*node)
                                      : NextElementInTree(*node)) {
      return neighbor;
    }
    return node->ParentOrShadowHostElement();
  }

  // selectNodeContents() of an element with no children selects nothing.
  Node* const start = range->StartContainer();
  if (start->IsElementNode() && !start->FirstChild() &&
      range->StartOffset() == 0) {
    return static_cast<Element*>(start);
  }

  // The node whose contents the range selected was removed from the tree.
  if (Node* const next_node = range->FirstNode()) {
    if (next_node->IsShadowRoot()) {
      return next_node->OwnerShadowHost();
    }
    // Blink walks the flat tree here, unlike its navigation, which walks
    // each scope's tree (crbug.com/606582).
    if (type == FocusType::kForward) {
      for (Node* previous = FlatTreePrevious(*next_node); previous;
           previous = FlatTreePrevious(*previous)) {
        if (previous->IsElementNode()) {
          return static_cast<Element*>(previous);
        }
      }
    }
    for (Node* next = next_node; next; next = FlatTreeNext(*next)) {
      if (next->IsElementNode()) {
        return static_cast<Element*>(next);
      }
    }
  }
  return nullptr;
}

bool Document::ApplyFragmentAnchorFocus(Node& anchor_node) {
  if (!HaveRenderBlockingResourcesLoaded()) {
    return false;
  }
  UpdateStyleAndLayoutTree();
  // The keyboard's user goes on from the fragment's element: it gets the
  // focus, scrolled into view, or sequential navigation starts there and the
  // focus leaves the element that had it, as other browsers do.
  if (anchor_node.IsElementNode() &&
      static_cast<Element&>(anchor_node).IsFocusable()) {
    static_cast<Element&>(anchor_node).Focus();
  } else {
    SetSequentialFocusNavigationStartingPoint(&anchor_node);
    ClearFocusedElement();
  }
  return true;
}

Document& Document::TopDocument() {
  Document* document = this;
  // LocalOwner() up: a frame's element is in its parent's document.
  while (const Frame* const frame = document->GetFrame()) {
    HTMLFrameOwnerElement* const owner = frame->Owner();
    if (!owner) {
      break;
    }
    document = &owner->GetDocument();
  }
  return *document;
}

void Document::EnqueueAutofocusCandidate(Element& element) {
  if (autofocus_processed_flag_) {
    return;
  }
  autofocus_candidates_.EraseIf(
      [&element](const Element* candidate) { return candidate == &element; });
  autofocus_candidates_.push_back(&element);
  AutofocusCandidatesChanged();
}

void Document::FlushAutofocusCandidates() {
  if (autofocus_processed_flag_ || autofocus_candidates_.empty()) {
    return;
  }
  // The focus of the document, or of a frame in it, or a fragment that
  // indicates a part of it, stops them all.
  if (AdjustedFocusedElementIn(*this)) {
    FinalizeAutofocus();
    window_->AddConsoleMessage(ConsoleLevel::kInfo,
                               "Autofocus processing was blocked because a "
                               "document already has a focused element.");
    return;
  }
  if (CssTarget()) {
    FinalizeAutofocus();
    window_->AddConsoleMessage(
        ConsoleLevel::kInfo,
        base::StrCat({"Autofocus processing was blocked because a document's "
                      "URL has a fragment '#",
                      GURL(url()).ref(), "'."}));
    return;
  }
  while (!autofocus_candidates_.empty()) {
    const cppgc::Persistent<Element> element(autofocus_candidates_[0]);
    Document* document = &element->GetDocument();
    // One of a document that no frame of this page shows any more.
    if (&document->TopDocument() != this) {
      autofocus_candidates_.erase(0);
      continue;
    }
    if (IsInIndeterminateObjectAncestor(*element) ||
        !IsScriptExecutionReady() || !HaveRenderBlockingStylesheetsLoaded()) {
      AutofocusCandidatesChanged();
      return;
    }
    autofocus_candidates_.erase(0);
    // A fragment that indicates a part of the element's document, or of one
    // of a frame around it, stops this one.
    if (document != this) {
      while (!document->CssTarget()) {
        const Frame* const frame = document->GetFrame();
        HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
        if (!owner) {
          break;
        }
        document = &owner->GetDocument();
      }
      if (document->CssTarget()) {
        window_->AddConsoleMessage(
            ConsoleLevel::kInfo,
            base::StrCat({"Autofocus processing was blocked because a "
                          "document's URL has a fragment '#",
                          GURL(document->url()).ref(), "'."}));
        continue;
      }
    }
    element->GetDocument().UpdateStyleAndLayoutTree();
    if (element->IsFocusable() || element->GetFocusableArea()) {
      FinalizeAutofocus();
      element->Focus();
    }
  }
  AutofocusCandidatesChanged();
}

void Document::FinalizeAutofocus() {
  autofocus_candidates_.clear();
  autofocus_processed_flag_ = true;
  AutofocusCandidatesChanged();
}

void Document::FinalizeAutofocusAfterFocusingSteps() {
  // Document::IsActive(), and TopFrameOrigin()->CanAccess() for a document
  // below the top.
  if (!window_ || !IsCurrentDocumentOfItsWindow() || !window_->HasContext() ||
      !window_->CanAccessTop()) {
    return;
  }
  TopDocument().FinalizeAutofocus();
}

HTMLDialogElement* Document::ActiveModalDialog() const {
  for (size_t i = top_layer_elements_.size(); i > 0; --i) {
    Element* const element = top_layer_elements_[i - 1];
    if (!element->HasHTMLTagName(u"dialog")) {
      continue;
    }
    // One that shows as a popover is there without being modal.
    auto* const dialog = static_cast<HTMLDialogElement*>(element);
    if (dialog->IsModal()) {
      return dialog;
    }
  }
  return nullptr;
}

void Document::AutofocusCandidatesChanged() {
  if (window_ && IsCurrentDocumentOfItsWindow()) {
    window_->SetHasAutofocusCandidates(HasAutofocusCandidates());
  }
}

}  // namespace mitto
