// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pointer_event_manager.h"

#include <stdint.h>

#include <string_view>
#include <vector>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/boundary_event_dispatcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_timing.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// PointerEventBoundaryEventDispatcher.
class PointerBoundaryDispatcher final : public BoundaryEventDispatcher {
 public:
  PointerBoundaryDispatcher(PointerEventManager& manager,
                            const PointerEvent& pointer_event)
      : BoundaryEventDispatcher(u"pointerover",
                                u"pointerout",
                                u"pointerenter",
                                u"pointerleave"),
        manager_(manager),
        pointer_event_(pointer_event) {}

 protected:
  void Dispatch(Node& target,
                Node* related_target,
                std::u16string_view type,
                bool check_for_listener) override {
    manager_.DispatchPointerEvent(
        &target,
        *PointerEventFactory::CreateFrom(pointer_event_, type, related_target),
        check_for_listener);
  }

 private:
  PointerEventManager& manager_;
  const PointerEvent& pointer_event_;
};

// `target`, or if it has gone from its document, the nearest element on the
// path of the event that is left.
Element* NonDeletedElementTarget(Element* target,
                                 const PointerEvent& pointer_event,
                                 const MouseEvent* mouse_event) {
  if (event_handling_util::IsInDocument(target)) {
    return target;
  }
  // Event path could be null if any of the events failed to get dispatched.
  const EventPath* path = pointer_event.GetEventPath();
  if (!path && mouse_event) {
    path = mouse_event->GetEventPath();
  }
  if (path) {
    for (size_t i = 0; i < path->size(); ++i) {
      Node& node = path->at(i).GetNode();
      if (node.IsElementNode() && event_handling_util::IsInDocument(&node)) {
        return static_cast<Element*>(&node);
      }
    }
  }
  return target;
}

bool IsRawUpdateOnlyInSecureContext() {
  const bindings::RuntimeFeatureSet* const features =
      bindings::PerIsolateData::FeaturesOf(v8::Isolate::GetCurrent());
  return !features ||
         features->IsEnabled(
             bindings::RuntimeFeature::kPointerRawUpdateOnlyInSecureContext);
}

}  // namespace

PointerEventManager::PointerEventManager(Document& document,
                                         MouseEventManager& manager)
    : document_(&document), mouse_event_manager_(&manager) {}

PointerEventManager::~PointerEventManager() = default;

void PointerEventManager::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(mouse_event_manager_);
  visitor->Trace(element_under_pointer_);
  visitor->Trace(capture_target_);
  visitor->Trace(pending_capture_target_);
  visitor->Trace(pointer_down_target_);
  visitor->Trace(pointer_up_target_);
}

WebInputEventResult PointerEventManager::DispatchPointerEvent(
    Node* target,
    PointerEvent& event,
    bool check_for_listener) {
  if (!target) {
    return WebInputEventResult::kNotHandled;
  }
  // We are about to dispatch this event. It has to be trusted at this point.
  event.SetTrusted(true);
  // Here, as Event Timing measures it whether or not anything listens.
  const EventTiming event_timing(target->GetDocument().GetFrame(), event);
  if (check_for_listener && !target->HasEventListeners(event.Type())) {
    return WebInputEventResult::kNotHandled;
  }
  if (event.Type() == u"pointerdown") {
    pointer_down_target_.Set(event_handling_util::OriginatingNodeOf(*target),
                             event);
  } else if (event.Type() == u"pointerup") {
    pointer_up_target_.Set(event_handling_util::OriginatingNodeOf(*target),
                           event);
  }
  return event_handling_util::ToWebInputEventResult(
      target->DispatchEventWithResult(&event));
}

void PointerEventManager::SetElementUnderPointer(
    const PointerEvent& pointer_event,
    Element* target) {
  Element* const exited_target = element_under_pointer_.Get();
  const bool original_exited_target_removed =
      element_under_pointer_.IsOriginalRemoved();
  element_under_pointer_.Set(target);
  PointerBoundaryDispatcher(*this, pointer_event)
      .SendBoundaryEvents(exited_target, original_exited_target_removed,
                          target);
}

Element* PointerEventManager::ProcessCaptureAndPositionOfPointerEvent(
    const PointerEvent& pointer_event,
    Element* hit_test_target,
    const WebMouseEvent& mouse_event) {
  ProcessPendingPointerCapture(pointer_event);

  Element* const effective_target =
      capture_target_ ? capture_target_.Get() : hit_test_target;

  SetElementUnderPointer(pointer_event, effective_target);
  mouse_event_manager_->SetElementUnderMouse(effective_target, mouse_event);
  return effective_target;
}

void PointerEventManager::ProcessPendingPointerCapture(
    const PointerEvent& pointer_event) {
  Element* const capture_target = capture_target_.Get();
  Element* const pending_capture_target = pending_capture_target_.Get();
  if (capture_target == pending_capture_target) {
    return;
  }

  const auto dispatch = [&](Node& target, std::u16string_view type) {
    DispatchPointerEvent(
        &target, *PointerEventFactory::CreateFrom(
                     pointer_event, type, pointer_event.RelatedTarget()));
  };
  // We have to check whether the pointerCaptureTarget is null or not because
  // we are checking whether it is still connected to its document or not.
  if (capture_target) {
    // Re-target lostpointercapture to the document when the element is
    // no longer participating in the tree.
    capture_target_ = nullptr;
    dispatch(capture_target->IsConnected() ? static_cast<Node&>(*capture_target)
                                           : capture_target->GetDocument(),
             u"lostpointercapture");
  }

  if (pending_capture_target && pending_capture_target->IsConnected()) {
    SetElementUnderPointer(pointer_event, pending_capture_target);
    dispatch(*pending_capture_target, u"gotpointercapture");
    if (pending_capture_target->IsConnected()) {
      capture_target_ = pending_capture_target;
    } else {
      // As a result of dispatching gotpointercapture the capture node was
      // removed.
      dispatch(pending_capture_target->GetDocument(), u"lostpointercapture");
    }
  }
}

bool PointerEventManager::IsActive(int32_t pointer_id) const {
  return pointer_id == PointerEventFactory::kMouseId;
}

bool PointerEventManager::IsPointerIdActiveOnFrame(int32_t pointer_id) const {
  const Element* const last_element_receiving_event =
      element_under_pointer_.Get();
  return IsActive(pointer_id) && last_element_receiving_event &&
         &last_element_receiving_event->GetDocument() == document_.Get();
}

bool PointerEventManager::SetPointerCapture(int32_t pointer_id,
                                            Element& target) {
  if (!IsPointerIdActiveOnFrame(pointer_id) ||
      !pointer_event_factory_.IsActiveButtonsState()) {
    return false;
  }
  pending_capture_target_ = &target;
  return true;
}

bool PointerEventManager::ReleasePointerCapture(int32_t pointer_id,
                                                const Element& target) {
  // Only the element that is going to get the next pointer event can release
  // the capture. Note that this might be different from
  // |m_pointercaptureTarget|. |m_pointercaptureTarget| holds the element
  // that had the capture until now and has been receiving the pointerevents
  // but |m_pendingPointerCaptureTarget| indicated the element that gets the
  // very next pointer event. They will be the same if there was no change in
  // capturing of a particular |pointerId|. See crbug.com/614481.
  if (!HasPointerCapture(pointer_id, target)) {
    return false;
  }
  pending_capture_target_ = nullptr;
  return true;
}

bool PointerEventManager::HasPointerCapture(int32_t pointer_id,
                                            const Element& target) const {
  return IsPointerIdActiveOnFrame(pointer_id) &&
         pending_capture_target_.Get() == &target;
}

void PointerEventManager::SendMouseAndPointerBoundaryEvents(
    Element* entered_element,
    const WebMouseEvent& mouse_event) {
  // Mouse event type does not matter as this pointerevent will only be used
  // to create boundary pointer events and its type will be overridden in
  // `SendBoundaryEvents` function.
  const PointerEvent* const dummy_pointer_event = pointer_event_factory_.Create(
      mouse_event, /*coalesced_events=*/{}, /*predicted_events=*/{},
      document_->DefaultView());
  ProcessCaptureAndPositionOfPointerEvent(*dummy_pointer_event, entered_element,
                                          mouse_event);
}

WebInputEventResult PointerEventManager::SendMousePointerEvent(
    Element* target,
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events,
    bool skip_click_dispatch) {
  // Fetch the last_mouse_position for creating MouseEvent before
  // pointer_event_factory updates it.
  const gfx::PointF last_mouse_position =
      pointer_event_factory_.GetLastPointerPosition(mouse_event);
  PointerEvent* const pointer_event =
      pointer_event_factory_.Create(mouse_event, coalesced_events,
                                    predicted_events, document_->DefaultView());

  const bool is_down = mouse_event.type == WebMouseEvent::Type::kMouseDown;
  const bool is_up = mouse_event.type == WebMouseEvent::Type::kMouseUp;

  // This is for when the mouse is released outside of the page.
  if (!mouse_event.IsFake() && !mouse_event.IsButton() &&
      !pointer_event->Buttons()) {
    ReleaseMousePointerCapture();
    // Send got/lostpointercapture rightaway if necessary.
    ProcessPendingPointerCapture(*pointer_event);
    prevent_mouse_event_ = false;
  }

  Element* const effective_target = ProcessCaptureAndPositionOfPointerEvent(
      *pointer_event, target, mouse_event);

  // Don't send fake mouse event to the DOM.
  if (mouse_event.IsFake()) {
    return WebInputEventResult::kHandledSuppressed;
  }

  if (mouse_event.IsButton() && pointer_event->Type() == u"pointermove" &&
      document_->GetFrame() &&
      event_handling_util::HasPointerRawUpdateListeners(
          event_handling_util::LocalRootOf(*document_->GetFrame()),
          /*in_any_process=*/false) &&
      document_->DefaultView() &&
      (document_->DefaultView()->IsSecureContext() ||
       !IsRawUpdateOnlyInSecureContext())) {
    // This is a chorded button move event. We need to also send a
    // pointerrawupdate for it.
    DispatchPointerEvent(
        effective_target,
        *PointerEventFactory::CreateFrom(*pointer_event, u"pointerrawupdate",
                                         pointer_event->RelatedTarget()));
  }

  WebInputEventResult result =
      DispatchPointerEvent(effective_target, *pointer_event);

  if (result != WebInputEventResult::kNotHandled &&
      pointer_event->Type() == u"pointerdown") {
    prevent_mouse_event_ = true;
  }

  // Calculate mouse target if either compatibility mouse event or click event
  // or both should be sent.
  Element* const mouse_target = mouse_event_manager_->GetElementUnderMouse();

  // Dispatch compat mouse events.
  MouseEvent* dispatched_mouse_event = nullptr;
  if (!prevent_mouse_event_) {
    const MouseEventManager::Dispatched dispatched =
        mouse_event_manager_->DispatchMouseEvent(
            mouse_target,
            is_down ? u"mousedown"
            : is_up ? u"mouseup"
                    : u"mousemove",
            mouse_event, &last_mouse_position, /*related_target=*/nullptr);
    dispatched_mouse_event = dispatched.event;
    result = event_handling_util::MergeEventResult(result, dispatched.result);
  }

  const bool consider_click_dispatch =
      !skip_click_dispatch && is_up && mouse_target;
  // Remember the capture target for the click dispatch later.
  Element* const captured_click_target =
      consider_click_dispatch ? capture_target_.Get() : nullptr;
  const bool is_pointerup = pointer_event->Type() == u"pointerup";

  if (is_pointerup) {
    ReleaseMousePointerCapture();
    prevent_mouse_event_ = false;

    // Update `target` before processing pending pointer capture below.
    //
    // To find the new position under the pointer, we perform a hit-test again
    // if a pointer-capture is going to be released now; otherwise we use the
    // original hit-test target (or its ancestor in the event-path if it has
    // been removed from DOM).
    if (capture_target_) {
      const HitTestResult hit_test_result =
          event_handling_util::PerformMouseEventHitTest(
              *document_, mouse_event.position_in_widget,
              HitTestRequest::kRelease);
      target = hit_test_result.InnerElement();
      document_->UpdateHoverActiveState(hit_test_result.GetHitTestRequest(),
                                        target);
    } else {
      target = NonDeletedElementTarget(target, *pointer_event,
                                       dispatched_mouse_event);
    }
  }

  if (consider_click_dispatch) {
    ProcessPendingPointerCapture(*pointer_event);
    Element* click_mouse_target = mouse_target;
    if (click_mouse_target->GetPseudoId() != kPseudoIdNone &&
        !event_handling_util::IsInDocument(click_mouse_target)) {
      click_mouse_target = mouse_event_manager_->GetElementUnderMouse();
    }
    mouse_event_manager_->DispatchMouseClickIfNeeded(
        click_mouse_target, captured_click_target, mouse_event,
        pointer_down_target_, pointer_up_target_);
    pointer_down_target_.node = nullptr;
    pointer_up_target_.node = nullptr;
  }

  // Send got/lostpointercapture rightaway if necessary.
  if (is_pointerup) {
    // Fix `target` if it was removed by the click event handler.
    if (consider_click_dispatch) {
      target = NonDeletedElementTarget(target, *pointer_event,
                                       dispatched_mouse_event);
    }

    // If a click was dispatched above, the following call only sets element
    // under pointer/mouse and skips sending got/lostpointercapture events.
    ProcessCaptureAndPositionOfPointerEvent(*pointer_event, target,
                                            mouse_event);
  }
  return result;
}

WebInputEventResult PointerEventManager::DirectDispatchMousePointerEvent(
    Element& target,
    const WebMouseEvent& mouse_event,
    std::u16string_view mouse_event_type,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events) {
  // Fetch the last_mouse_position for creating MouseEvent before
  // pointer_event_factory updates it.
  const gfx::PointF last_mouse_position =
      pointer_event_factory_.GetLastPointerPosition(mouse_event);
  PointerEvent* const pointer_event = pointer_event_factory_.Create(
      mouse_event, coalesced_events, predicted_events,
      target.GetDocument().DefaultView());
  if (mouse_event.IsFake()) {
    return WebInputEventResult::kHandledSuppressed;
  }

  // CreateAndDispatchPointerEvent(), which has none for a "mouseout".
  WebInputEventResult result = WebInputEventResult::kNotHandled;
  if (mouse_event_type != u"mouseout") {
    ProcessCaptureAndPositionOfPointerEvent(*pointer_event, &target,
                                            mouse_event);
    result = DispatchPointerEvent(&target, *pointer_event);
  }
  return event_handling_util::MergeEventResult(
      result, mouse_event_manager_
                  ->DispatchMouseEvent(&target, mouse_event_type, mouse_event,
                                       &last_mouse_position,
                                       /*related_target=*/nullptr)
                  .result);
}

WebInputEventResult PointerEventManager::HandleRawUpdate(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  Window* const window = document_->DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  // What ran since the event was queued may have taken the listeners away.
  if (!frame || !event_handling_util::HasPointerRawUpdateListeners(
                    *frame, /*in_any_process=*/false)) {
    return WebInputEventResult::kHandledSystem;
  }
  if (!window->IsSecureContext() && IsRawUpdateOnlyInSecureContext()) {
    return WebInputEventResult::kHandledSystem;
  }

  // ComputePointerEventTarget(): the element that will be capturing this event,
  // which `capture_target_` may not be yet, or what the hit test finds.
  constexpr HitTestRequest::HitTestRequestType kHitType =
      HitTestRequest::kTouchEvent | HitTestRequest::kReadOnly |
      HitTestRequest::kActive;
  Element* target = pending_capture_target_.Get();
  Document* document = target ? nullptr : document_.Get();
  while (document) {
    const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
        *document, mouse_event.position_in_widget, kHitType);
    if (!result.InnerElement()) {
      break;
    }
    target = result.InnerElement();
    Frame* const subframe = event_handling_util::GetTargetSubframe(result);
    document = subframe && IsInSameProcess(window->Process(),
                                           subframe->DomWindow()->Process())
                   ? event_handling_util::DocumentOf(*subframe)
                   : nullptr;
  }

  // The event's place is that in the window of this document, also for an
  // element of a frame in it, as Blink has it.
  PointerEvent* const pointer_event = pointer_event_factory_.CreateRawUpdate(
      mouse_event, coalesced_events, window);
  // Fake events should not be forwarded to the DOM.
  if (mouse_event.IsFake()) {
    return WebInputEventResult::kHandledSuppressed;
  }
  DispatchPointerEvent(target, *pointer_event);
  return WebInputEventResult::kHandledSystem;
}

void PointerEventManager::HandlePointerInterruption(
    base::TimeTicks time_stamp) {
  PointerEvent* const pointer_event =
      pointer_event_factory_.CreateCancel(time_stamp);
  // If we are sending a pointercancel we have sent the pointerevent to some
  // target before.
  DispatchPointerEvent(
      capture_target_ ? capture_target_.Get() : element_under_pointer_.Get(),
      *pointer_event);
  ReleaseMousePointerCapture();
  // Send the leave/out events and lostpointercapture if needed. The element
  // under the mouse stays the one that has the events of the mouse.
  ProcessPendingPointerCapture(*pointer_event);
  SetElementUnderPointer(*pointer_event, /*target=*/nullptr);
}

void PointerEventManager::NodeWillBeRemoved(Node& node) {
  element_under_pointer_.NodeWillBeRemoved(node);
  // ElementRemoved(). An element that moveBefore() moves keeps the mouse.
  if (pending_capture_target_ &&
      !document_->StatePreservingAtomicMoveInProgress() &&
      node.IsShadowIncludingInclusiveAncestorOf(*pending_capture_target_)) {
    pending_capture_target_ = nullptr;
  }
}

void PointerEventManager::PseudoElementWillBeRemoved(
    PseudoElement& pseudo_element,
    Element& parent) {
  element_under_pointer_.PseudoElementWillBeRemoved(pseudo_element, parent);
}

}  // namespace mitto
