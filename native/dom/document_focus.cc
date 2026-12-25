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
// The focus of a document, as Blink's Document has it: the element that has
// it, the focus update steps that move it, and the fixups that take it away
// from an element that is removed or can't have it any more.
//
// The page always has the focus (focus_controller.h), so every move fires its
// events. Nothing of a display lock or a snap container hears of a move, as a
// Page has neither, and no EditContext is there to be activated.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc

#include <utility>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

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

    // The page has the focus, so the blur events fire unless the element is
    // being removed with OmitBlurEventOnElementRemoval, which is not in
    // Chrome 157.
    if (params.blur_event_behavior == BlurEventBehavior::kFire) {
      old_focused_element->DispatchBlurEvent(new_focused_element, params.type);
      if (focused_element_) {
        handler_shifted_focus();
      }
      old_focused_element->DispatchFocusOutEvent(u"focusout",
                                                 new_focused_element);
      old_focused_element->DispatchFocusOutEvent(u"DOMFocusOut",
                                                 new_focused_element);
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
    // SetSequentialFocusNavigationStartingPoint() and focusgroup's memory of
    // the last focused item: sequential navigation (roadmap, M9).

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
    if (shifted()) {
      return false;
    }
    UpdateStyleAndLayout();
    focused_element_->UpdateSelectionOnFocus(params.selection_behavior,
                                             params.options);

    focused_element_->DispatchFocusEvent(old_focused_element, params.type);
    if (shifted()) {
      return false;
    }
    focused_element_->DispatchFocusInEvent(u"focusin", old_focused_element,
                                           params.type);
    if (shifted()) {
      return false;
    }
    focused_element_->DispatchFocusInEvent(u"DOMFocusIn", old_focused_element,
                                           params.type);
    if (shifted()) {
      return false;
    }
  }

  // NotifyFocusedElementChanged() tells the accessibility tree and the
  // browser, neither of which a Page has.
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
    // moveBefore() keeps the focus, where Blink has the selection's
    // appearance follow the node once it is laid out.
    if (StatePreservingAtomicMoveInProgress()) {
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

}  // namespace mitto
