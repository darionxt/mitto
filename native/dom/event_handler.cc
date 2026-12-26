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
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event_manager.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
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
  visitor->Trace(capturing_subframe_element_);
}

WebInputEventResult EventHandler::HandleQueuedMouseEvent(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  const std::vector<WebMouseEvent> predicted_events =
      event_prediction_.HandleEvents(mouse_event, coalesced_events);
  switch (mouse_event.type) {
    case WebMouseEvent::Type::kMouseDown:
      return HandleMousePressEvent(mouse_event);
    case WebMouseEvent::Type::kMouseUp:
      return HandleMouseReleaseEvent(mouse_event);
    case WebMouseEvent::Type::kMouseMove:
    case WebMouseEvent::Type::kMouseLeave:
      return HandleMouseMoveOrLeaveEvent(mouse_event, coalesced_events,
                                         predicted_events);
  }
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

  // Mouse states need to be reset when mouse move with no button down.
  // This is for popup/context_menu opened at mouse_down event and
  // mouse_release is not handled in page.
  // crbug.com/527582
  if (mouse_event.button == WebPointerProperties::Button::kNoButton &&
      !mouse_event.IsFake()) {
    mouse_event_manager_->ReleaseMousePress();
    ReleaseMouseCaptureFromLocalRoot();
  }

  HitTestRequest::HitTestRequestType hit_type = HitTestRequest::kMove;
  if (mouse_event_manager_->MousePressed()) {
    hit_type |= HitTestRequest::kActive;
  }

  // We don't want to do a hit-test in MouseLeave scenarios because there
  // might actually be some other frame above this one at the specified
  // coordinate. So we avoid the hit test but still clear the hover/active
  // state.
  MouseEventTarget mouse_event_target;
  if (mouse_event.type == WebMouseEvent::Type::kMouseLeave) {
    document_->UpdateHoverActiveState(HitTestRequest(hit_type), nullptr);
  } else {
    mouse_event_target = GetMouseEventTarget(hit_type, mouse_event);
  }
  Element* const target = mouse_event_target.element;
  Frame* const current_subframe = mouse_event_target.subframe;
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
    pointer_event_manager_->SendMouseAndPointerBoundaryEvents(
        EffectiveMouseEventTargetElement(target), mouse_event);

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
      EffectiveMouseEventTargetElement(target), mouse_event, coalesced_events,
      predicted_events);
  if (mouse_event.type == WebMouseEvent::Type::kMouseLeave) {
    pointer_event_manager_->RemoveLastMousePosition();
  }
  return event_result;
}

WebInputEventResult EventHandler::HandleMousePressEvent(
    const WebMouseEvent& mouse_event) {
  mouse_event_manager_->HandleMousePressEventUpdateStates(mouse_event);
  Window* const window = document_->DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return WebInputEventResult::kNotHandled;
  }
  const base::WeakPtr<Frame> weak_frame = frame->GetWeakPtr();

  MouseEventTarget target =
      GetMouseEventTarget(HitTestRequest::kActive, mouse_event);
  if (!target.node) {
    mouse_event_manager_->InvalidateClick();
    return WebInputEventResult::kNotHandled;
  }

  document_->SetSequentialFocusNavigationStartingPoint(target.node);

  if (target.subframe) {
    // PassMousePressEventToSubframe().
    const base::WeakPtr<Frame> subframe = target.subframe->GetWeakPtr();
    WebInputEventResult result =
        event_handling_util::DocumentOf(*subframe)
            ->EnsureEventHandler()
            .HandleMousePressEvent(mouse_event);
    if (result == WebInputEventResult::kNotHandled) {
      result = WebInputEventResult::kHandledSystem;
    }
    if (mouse_event_manager_->MousePressed()) {
      Element* const subframe_owner =
          subframe ? subframe->Owner() : nullptr;
      capturing_subframe_element_ =
          subframe_owner ? subframe_owner : target.element;
    }

    mouse_event_manager_->InvalidateClick();
    return result;
  }

  frame->NotifyUserActivation();

  mouse_event_manager_->SetMouseDown(target.element, mouse_event.click_count);

  WebInputEventResult event_result =
      pointer_event_manager_->SendMousePointerEvent(
          EffectiveMouseEventTargetElement(target.element), mouse_event,
          /*coalesced_events=*/{}, /*predicted_events=*/{});

  if (event_result == WebInputEventResult::kNotHandled) {
    event_result = mouse_event_manager_->HandleMouseFocus(
        window->GetInputDeviceCapabilities()->FiresTouchEvents(
            /*fires_touch=*/false));
  }

  if (event_result == WebInputEventResult::kNotHandled) {
    // Outermost main frames don't implicitly capture mouse input on MouseDown,
    // all subframes do (regardless of whether local or remote or fenced).
    if (weak_frame && weak_frame->Parent()) {
      CaptureMouseEventsToWidget(true);
    }

    // ShouldRefetchEventTarget().
    if (!target.node->ParentNode()) {
      target = HitTestForMouseEvent(
          HitTestRequest::kReadOnly | HitTestRequest::kActive, mouse_event);
    }
    event_result =
        mouse_event_manager_->HandleMousePressEvent(mouse_event, target.node);
  }
  return event_result;
}

WebInputEventResult EventHandler::HandleMouseReleaseEvent(
    const WebMouseEvent& mouse_event) {
  mouse_event_manager_->ReleaseMousePress();
  mouse_event_manager_->SetLastKnownMousePosition(mouse_event);

  const MouseEventTarget target =
      GetMouseEventTarget(HitTestRequest::kRelease, mouse_event);
  if (target.subframe) {
    return event_handling_util::DocumentOf(*target.subframe)
        ->EnsureEventHandler()
        .HandleMouseReleaseEvent(mouse_event);
  }

  const WebInputEventResult event_result =
      pointer_event_manager_->SendMousePointerEvent(
          EffectiveMouseEventTargetElement(target.element), mouse_event,
          /*coalesced_events=*/{}, /*predicted_events=*/{});

  mouse_event_manager_->HandleMouseReleaseEventUpdateStates();

  // crbug.com/1053385 release mouse capture only if there are no more mouse
  // buttons depressed
  if (!mouse_event.HasButtonDown()) {
    ReleaseMouseCaptureFromLocalRoot();
  }
  return event_result;
}

WebInputEventResult EventHandler::SendContextMenuEvent(
    const WebMouseEvent& mouse_event,
    Element* override_target_element) {
  // Clear mouse press state to avoid initiating a drag while context menu is
  // up.
  mouse_event_manager_->ReleaseMousePress();

  // This hit test must not modify the hover/active state. The input event
  // handler calling into this method should have done it by now
  // (https://crbug.com/358393574).
  Element* const target_element =
      override_target_element
          ? override_target_element
          : HitTestForMouseEvent(
                HitTestRequest::kActive | HitTestRequest::kReadOnly,
                mouse_event)
                .element;
  document_->UpdateStyleAndLayout();
  return mouse_event_manager_
      ->DispatchMouseEvent(EffectiveMouseEventTargetElement(target_element),
                           u"contextmenu", mouse_event,
                           /*last_position=*/nullptr,
                           /*related_target=*/nullptr)
      .result;
}

EventHandler::MouseEventTarget EventHandler::GetMouseEventTarget(
    HitTestRequest::HitTestRequestType request_type,
    const WebMouseEvent& mouse_event) {
  if (mouse_event.type == WebMouseEvent::Type::kMouseDown) {
    return HitTestForMouseEvent(request_type, mouse_event);
  }
  Frame* const subframe =
      LocalSubframeOf(event_handling_util::SubframeForTargetNode(
          capturing_subframe_element_.Get()));
  Element* const capture_target =
      subframe ? capturing_subframe_element_.Get()
               : pointer_event_manager_->GetMouseCaptureTarget();
  if (!capture_target) {
    return HitTestForMouseEvent(request_type, mouse_event);
  }
  document_->UpdateHoverActiveState(HitTestRequest(request_type),
                                    capture_target);
  return {.element = capture_target,
          .node = capture_target,
          .subframe = subframe};
}

EventHandler::MouseEventTarget EventHandler::HitTestForMouseEvent(
    HitTestRequest::HitTestRequestType request_type,
    const WebMouseEvent& mouse_event) {
  const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
      *document_, mouse_event.position_in_widget, request_type);
  Element* const element = result.InnerPossiblyPseudoElement();
  if (!result.GetHitTestRequest().ReadOnly()) {
    document_->UpdateHoverActiveState(result.GetHitTestRequest(), element);
  }
  return {.element = element,
          .node = result.InnerNode(),
          .subframe =
              LocalSubframeOf(event_handling_util::GetTargetSubframe(result))};
}

Element* EventHandler::EffectiveMouseEventTargetElement(
    Element* target_element) const {
  Element* const capture_target =
      pointer_event_manager_->GetMouseCaptureTarget();
  return capture_target ? capture_target : target_element;
}

Frame* EventHandler::LocalSubframeOf(Frame* frame) const {
  const Window* const window = document_->DefaultView();
  // A frame of another process gets the mouse from the browser process.
  return frame && window &&
                 IsInSameProcess(window->Process(),
                                 frame->DomWindow()->Process())
             ? frame
             : nullptr;
}

bool EventHandler::IsPointerEventActive(int32_t pointer_id) const {
  return pointer_event_manager_->IsActive(pointer_id);
}

void EventHandler::SetPointerCapture(int32_t pointer_id, Element& target) {
  if (pointer_event_manager_->SetPointerCapture(pointer_id, target)) {
    CaptureMouseEventsToWidget(true);
  }
}

void EventHandler::ReleasePointerCapture(int32_t pointer_id,
                                         const Element& target) {
  if (pointer_event_manager_->ReleasePointerCapture(pointer_id, target)) {
    CaptureMouseEventsToWidget(false);
  }
}

bool EventHandler::HasPointerCapture(int32_t pointer_id,
                                     const Element& target) const {
  return pointer_event_manager_->HasPointerCapture(pointer_id, target);
}

void EventHandler::CaptureMouseEventsToWidget(bool capture) {
  Frame* const frame = document_->GetFrame();
  if (!frame) {
    return;
  }
  Frame& local_root = event_handling_util::LocalRootOf(*frame);
  Document* const document = event_handling_util::DocumentOf(local_root);
  if (!document) {
    return;
  }
  EventHandler& event_handler = document->EnsureEventHandler();
  if (capture == event_handler.is_widget_capturing_mouse_events_) {
    return;
  }
  local_root.Top().GetFrameWidget().SetMouseCapture(local_root, capture);
  event_handler.is_widget_capturing_mouse_events_ = capture;
}

void EventHandler::ReleaseMouseCaptureFromLocalRoot() {
  CaptureMouseEventsToWidget(false);

  Frame* const frame = document_->GetFrame();
  Document* const document =
      frame ? event_handling_util::DocumentOf(
                  event_handling_util::LocalRootOf(*frame))
            : nullptr;
  if (document) {
    document->EnsureEventHandler().ReleaseMouseCaptureFromCurrentFrame();
  }
}

void EventHandler::ReleaseMouseCaptureFromCurrentFrame() {
  if (Frame* const subframe =
          LocalSubframeOf(event_handling_util::SubframeForTargetNode(
              capturing_subframe_element_.Get()))) {
    event_handling_util::DocumentOf(*subframe)
        ->EnsureEventHandler()
        .ReleaseMouseCaptureFromCurrentFrame();
  }
  pointer_event_manager_->ReleaseMousePointerCapture();
  capturing_subframe_element_ = nullptr;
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
  const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
      *document_, mouse_event_manager_->LastKnownMousePosition(),
      HitTestRequest::kMove);
  document_->UpdateHoverActiveState(result.GetHitTestRequest(),
                                    result.InnerPossiblyPseudoElement());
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

void EventHandler::HandlePseudoElementRemoval(PseudoElement& pseudo_element) {
  mouse_event_manager_->PseudoElementWillBeRemoved(pseudo_element);
  pointer_event_manager_->PseudoElementWillBeRemoved(pseudo_element);
}

}  // namespace mitto
