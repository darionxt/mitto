// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pointer_event_manager.h"

#include <string_view>
#include <vector>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/boundary_event_dispatcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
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
    manager_.DispatchPointerEvent(&target,
                                  *PointerEventFactory::CreateBoundaryEvent(
                                      pointer_event_, type, related_target),
                                  check_for_listener);
  }

 private:
  PointerEventManager& manager_;
  const PointerEvent& pointer_event_;
};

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
  element_under_pointer_.Trace(visitor);
}

WebInputEventResult PointerEventManager::DispatchPointerEvent(
    Node* target,
    PointerEvent& event,
    bool check_for_listener) {
  if (!target ||
      (check_for_listener && !target->HasEventListeners(event.Type()))) {
    return WebInputEventResult::kNotHandled;
  }
  // We are about to dispatch this event. It has to be trusted at this point.
  event.SetTrusted(true);
  return event_handling_util::ToWebInputEventResult(
      target->DispatchEventWithResult(&event));
}

void PointerEventManager::SetElementUnderPointer(
    const PointerEvent& pointer_event,
    Element* target,
    const WebMouseEvent& mouse_event) {
  Element* const exited_target = element_under_pointer_.Get();
  const bool original_exited_target_removed =
      element_under_pointer_.IsOriginalRemoved();
  element_under_pointer_.Set(target);
  PointerBoundaryDispatcher(*this, pointer_event)
      .SendBoundaryEvents(exited_target, original_exited_target_removed,
                          target);
  mouse_event_manager_->SetElementUnderMouse(target, mouse_event);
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
  SetElementUnderPointer(*dummy_pointer_event, entered_element, mouse_event);
}

WebInputEventResult PointerEventManager::SendMousePointerEvent(
    Element* target,
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events) {
  // Fetch the last_mouse_position for creating MouseEvent before
  // pointer_event_factory updates it.
  const gfx::PointF last_mouse_position =
      pointer_event_factory_.GetLastPointerPosition(mouse_event);
  PointerEvent* const pointer_event =
      pointer_event_factory_.Create(mouse_event, coalesced_events,
                                    predicted_events, document_->DefaultView());

  SetElementUnderPointer(*pointer_event, target, mouse_event);

  // Don't send fake mouse event to the DOM.
  if (mouse_event.IsFake()) {
    return WebInputEventResult::kHandledSuppressed;
  }

  const WebInputEventResult result =
      DispatchPointerEvent(target, *pointer_event);
  // Dispatch compat mouse events.
  return event_handling_util::MergeEventResult(
      result, mouse_event_manager_->DispatchMouseEvent(
                  mouse_event_manager_->GetElementUnderMouse(), u"mousemove",
                  mouse_event, &last_mouse_position,
                  /*related_target=*/nullptr));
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

  // ComputePointerEventTarget().
  constexpr HitTestRequest::HitTestRequestType kHitType =
      HitTestRequest::kTouchEvent | HitTestRequest::kReadOnly |
      HitTestRequest::kActive;
  Element* target = nullptr;
  Document* document = document_.Get();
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

void PointerEventManager::NodeWillBeRemoved(Node& node) {
  element_under_pointer_.NodeWillBeRemoved(node);
}

void PointerEventManager::PseudoElementWillBeRemoved(
    PseudoElement& pseudo_element,
    Element& parent) {
  element_under_pointer_.PseudoElementWillBeRemoved(pseudo_element, parent);
}

}  // namespace mitto
