// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
// Copyright (C) 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights reserved.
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

#include "mitto/dom/event_handler.h"

#include <vector>

#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event_manager.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// FrameTree::IsDescendantOf().
bool IsDescendantOf(const Frame& frame, const Frame& ancestor) {
  for (const Frame* parent = frame.Parent(); parent;
       parent = parent->Parent()) {
    if (parent == &ancestor) {
      return true;
    }
  }
  return false;
}

}  // namespace

EventHandler::EventHandler(Document& document)
    : document_(&document),
      mouse_event_manager_(
          bindings::MakeGarbageCollected<MouseEventManager>(document)),
      pointer_event_manager_(
          bindings::MakeGarbageCollected<PointerEventManager>(
              document,
              *mouse_event_manager_)) {}

EventHandler::~EventHandler() = default;

void EventHandler::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(mouse_event_manager_);
  visitor->Trace(pointer_event_manager_);
}

WebInputEventResult EventHandler::HandleQueuedMouseEvent(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  return HandleMouseMoveOrLeaveEvent(
      mouse_event, coalesced_events,
      event_prediction_.HandleEvents(mouse_event, coalesced_events));
}

WebInputEventResult EventHandler::HandlePointerRawUpdate(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  return pointer_event_manager_->HandleRawUpdate(mouse_event, coalesced_events);
}

WebInputEventResult EventHandler::HandleMouseMoveOrLeaveEvent(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events) {
  Window* const window = document_->DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return WebInputEventResult::kNotHandled;
  }

  mouse_event_manager_->SetLastKnownMousePosition(mouse_event);
  hover_task_ = 0;

  // We don't want to do a hit-test in MouseLeave scenarios because there
  // might actually be some other frame above this one at the specified
  // coordinate. So we avoid the hit test but still clear the hover/active
  // state.
  const HitTestResult result =
      mouse_event.type == WebMouseEvent::Type::kMouseLeave
          ? HitTestResult(HitTestRequest(HitTestRequest::kMove),
                          HitTestLocation(PhysicalOffset()))
          : event_handling_util::PerformMouseEventHitTest(
                *document_, mouse_event.position_in_widget,
                HitTestRequest::kMove);
  Element* const target = result.InnerPossiblyPseudoElement();
  document_->UpdateHoverState(target);
  Frame* current_subframe = event_handling_util::GetTargetSubframe(result);
  // A frame of another process gets the mouse from the browser process.
  if (current_subframe &&
      !IsInSameProcess(window->Process(),
                       current_subframe->DomWindow()->Process())) {
    current_subframe = nullptr;
  }
  const base::WeakPtr<Frame> subframe =
      current_subframe ? current_subframe->GetWeakPtr() : nullptr;

  // We want mouseouts to happen first, from the inside out.  First send a
  // move event to the last subframe so that it will fire mouseouts.
  if (last_mouse_move_event_subframe_ &&
      IsDescendantOf(*last_mouse_move_event_subframe_, *frame) &&
      last_mouse_move_event_subframe_.get() != current_subframe) {
    WebMouseEvent leave = mouse_event;
    leave.type = WebMouseEvent::Type::kMouseLeave;
    if (Document* const last_document =
            event_handling_util::DocumentOf(*last_mouse_move_event_subframe_)) {
      last_document->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(
          leave, /*coalesced_events=*/{}, /*predicted_events=*/{});
    }
  }

  WebInputEventResult event_result = WebInputEventResult::kNotHandled;
  if (current_subframe) {
    // Update over/out state before passing the event to the subframe.
    pointer_event_manager_->SendMouseAndPointerBoundaryEvents(target,
                                                              mouse_event);

    // Event dispatch in sendMouseAndPointerBoundaryEvents may have caused the
    // subframe of the target node to be detached from its LocalFrameView, in
    // which case the event should not be passed.
    if (Document* const subframe_document =
            subframe ? event_handling_util::DocumentOf(*subframe) : nullptr) {
      // PassMouseMoveEventToSubframe().
      event_result =
          subframe_document->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(
              mouse_event, coalesced_events, predicted_events);
      if (event_result == WebInputEventResult::kNotHandled) {
        event_result = WebInputEventResult::kHandledSystem;
      }
    }
  }

  last_mouse_move_event_subframe_ = subframe;

  if (event_result != WebInputEventResult::kNotHandled) {
    return event_result;
  }
  event_result = pointer_event_manager_->SendMousePointerEvent(
      target, mouse_event, coalesced_events, predicted_events);
  if (mouse_event.type == WebMouseEvent::Type::kMouseLeave) {
    pointer_event_manager_->RemoveLastMousePosition();
  }
  return event_result;
}

void EventHandler::ScheduleHoverStateUpdate() {
  Window* const window = document_->DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (hover_task_ || !tasks || mouse_event_manager_->IsMousePositionUnknown()) {
    return;
  }
  hover_task_ = ++last_hover_task_;
  tasks->PostTask(TaskType::kUserInteraction,
                  base::BindOnce(
                      [](const cppgc::WeakPersistent<EventHandler>& handler,
                         uint64_t task) {
                        if (handler && handler->hover_task_ == task) {
                          handler->hover_task_ = 0;
                          handler->HoverTimerFired();
                        }
                      },
                      cppgc::WeakPersistent<EventHandler>(this), hover_task_));
}

void EventHandler::HoverTimerFired() {
  document_->UpdateHoverState(
      event_handling_util::PerformMouseEventHitTest(
          *document_, mouse_event_manager_->LastKnownMousePosition(),
          HitTestRequest::kMove)
          .InnerPossiblyPseudoElement());
}

void EventHandler::MarkHoverStateDirty() {
  mouse_event_manager_->MarkHoverStateDirty();
}

void EventHandler::RecomputeMouseHoverStateIfNeeded() {
  mouse_event_manager_->RecomputeMouseHoverStateIfNeeded();
}

void EventHandler::NodeWillBeRemoved(Node& node) {
  mouse_event_manager_->NodeWillBeRemoved(node);
  pointer_event_manager_->NodeWillBeRemoved(node);
}

void EventHandler::HandlePseudoElementRemoval(PseudoElement& pseudo_element,
                                              Element& parent) {
  mouse_event_manager_->PseudoElementWillBeRemoved(pseudo_element, parent);
  pointer_event_manager_->PseudoElementWillBeRemoved(pseudo_element, parent);
}

}  // namespace mitto
