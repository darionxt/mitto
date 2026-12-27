// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/mouse_event_manager.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/boundary_event_dispatcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/machine_cursor.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/mouse_event_geometry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {
namespace {

// MouseEventBoundaryEventDispatcher.
class MouseBoundaryDispatcher final : public BoundaryEventDispatcher {
 public:
  MouseBoundaryDispatcher(MouseEventManager& manager,
                          const WebMouseEvent& mouse_event)
      : BoundaryEventDispatcher(u"mouseover",
                                u"mouseout",
                                u"mouseenter",
                                u"mouseleave"),
        manager_(manager),
        mouse_event_(mouse_event) {}

 protected:
  void Dispatch(Node& target,
                Node* related_target,
                std::u16string_view type,
                bool check_for_listener) override {
    manager_.DispatchMouseEvent(&target, type, mouse_event_,
                                /*last_position=*/nullptr, related_target,
                                check_for_listener);
  }

 private:
  MouseEventManager& manager_;
  const WebMouseEvent& mouse_event_;
};

}  // namespace

ElementUnderPointer::ElementUnderPointer() = default;
ElementUnderPointer::~ElementUnderPointer() = default;

void ElementUnderPointer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
}

void ElementUnderPointer::Set(Element* element) {
  element_ = element;
  is_original_removed_ = false;
}

void ElementUnderPointer::NodeWillBeRemoved(Node& node) {
  if (!element_ || !node.IsShadowIncludingInclusiveAncestorOf(
                       event_handling_util::OriginatingNodeOf(*element_))) {
    return;
  }
  Node* remaining_node = node.ParentNode();
  CHECK(remaining_node);
  if (remaining_node->IsShadowRoot()) {
    remaining_node = remaining_node->ParentOrShadowHostNode();
  }
  element_ = remaining_node->IsElementNode()
                 ? static_cast<Element*>(remaining_node)
                 : nullptr;
  is_original_removed_ = true;
}

void ElementUnderPointer::PseudoElementWillBeRemoved(
    PseudoElement& pseudo_element,
    Element& parent) {
  if (element_.Get() != &pseudo_element) {
    return;
  }
  element_ = &parent;
  is_original_removed_ = true;
}

MouseEventManager::MouseEventManager(Document& document)
    : document_(&document) {}

MouseEventManager::~MouseEventManager() = default;

void MouseEventManager::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  element_under_mouse_.Trace(visitor);
}

// static
void MouseEventManager::SetCoordinates(const WebMouseEvent& mouse_event,
                                       const Window* window,
                                       bindings::MouseEventInit& init) {
  if (window && window->GetFrame()) {
    gfx::PointF client_point = event_handling_util::ConvertFromRootFrame(
        *window->GetFrame(), mouse_event.position_in_widget);
    client_point.Scale(1.0f / LayoutZoomFactor(window));
    init.client_x = client_point.x();
    init.client_y = client_point.y();
  }
  init.screen_x = mouse_event.position_in_screen.x();
  init.screen_y = mouse_event.position_in_screen.y();
}

WebInputEventResult MouseEventManager::DispatchMouseEvent(
    Node* target,
    std::u16string_view type,
    const WebMouseEvent& mouse_event,
    const gfx::PointF* last_position,
    Node* related_target,
    bool check_for_listener) {
  if (!target || (check_for_listener && !target->HasEventListeners(type))) {
    return WebInputEventResult::kNotHandled;
  }

  // SetMouseEventAttributes().
  Window* const window = target->GetDocument().DefaultView();
  const bool is_enter_or_leave = type == u"mouseenter" || type == u"mouseleave";
  bindings::MouseEventInit init;
  init.bubbles = !is_enter_or_leave;
  init.cancelable = !is_enter_or_leave;
  init.composed = !is_enter_or_leave;
  init.view = window;
  init.detail = 0;
  init.related_target = related_target;
  SetCoordinates(mouse_event, window, init);
  if (last_position && mouse_event.type == WebMouseEvent::Type::kMouseMove) {
    // movementX/Y is type int for now, so we need to truncated the coordinates
    // before calculate movement.
    init.movement_x =
        base::saturated_cast<int>(mouse_event.position_in_screen.x()) -
        base::saturated_cast<int>(last_position->x());
    init.movement_y =
        base::saturated_cast<int>(mouse_event.position_in_screen.y()) -
        base::saturated_cast<int>(last_position->y());
  }
  init.button = static_cast<int16_t>(mouse_event.button);
  init.buttons =
      MouseEvent::WebInputEventModifiersToButtons(mouse_event.modifiers);
  UIEventWithKeyState::SetFromWebInputEventModifiers(init,
                                                     mouse_event.modifiers);
  init.source_capabilities =
      window ? window->GetInputDeviceCapabilities()->FiresTouchEvents(false)
             : nullptr;

  MouseEvent* const event =
      bindings::MakeGarbageCollected<MouseEvent>(std::u16string(type), init);
  event->SetPlatformTimeStamp(mouse_event.time_stamp);
  event->SetTrusted(true);
  return event_handling_util::ToWebInputEventResult(
      target->DispatchEventWithResult(event));
}

void MouseEventManager::SetElementUnderMouse(Element* target,
                                             const WebMouseEvent& mouse_event) {
  Element* last_element_under_mouse = element_under_mouse_.Get();
  const bool original_last_element_under_mouse_removed =
      element_under_mouse_.IsOriginalRemoved();
  element_under_mouse_.Set(target);

  if (last_element_under_mouse &&
      &last_element_under_mouse->GetDocument() != document_.Get()) {
    last_element_under_mouse = nullptr;
  }

  MouseBoundaryDispatcher(*this, mouse_event)
      .SendBoundaryEvents(last_element_under_mouse,
                          original_last_element_under_mouse_removed, target);
}

void MouseEventManager::SetLastKnownMousePosition(
    const WebMouseEvent& mouse_event) {
  is_mouse_position_unknown_ =
      mouse_event.type == WebMouseEvent::Type::kMouseLeave;
  last_known_mouse_position_ = mouse_event.position_in_widget;
  last_known_mouse_screen_position_ = mouse_event.position_in_screen;
}

void MouseEventManager::MarkHoverStateDirty() {
  hover_state_dirty_ = true;
  if (Frame* const frame = document_->GetFrame();
      frame && !is_mouse_position_unknown_) {
    frame->GetPageAnimator().ScheduleHoverUpdate();
  }
}

void MouseEventManager::RecomputeMouseHoverStateIfNeeded() {
  // JS listeners for this fake mouse event could force a re-layout, which calls
  // `MarkHoverStateDirty()` and sets `hover_state_dirty_` back to `true`.
  if (!std::exchange(hover_state_dirty_, false) || is_mouse_position_unknown_) {
    return;
  }
  // Don't dispatch a synthetic mouse move event if the mouse cursor is not
  // visible to the user.
  const Frame* const frame = document_->GetFrame();
  if (!frame || !machine_cursor::IsVisibleTo(*frame)) {
    return;
  }
  // Blink takes no modifiers from the keyboard but on a Mac. No pointer lock
  // and no drag stops this here.
  WebMouseEvent fake_mouse_move_event;
  fake_mouse_move_event.modifiers = WebInputEvent::kRelativeMotionEvent;
  fake_mouse_move_event.time_stamp = base::TimeTicks::Now();
  fake_mouse_move_event.position_in_widget = last_known_mouse_position_;
  fake_mouse_move_event.position_in_screen = last_known_mouse_screen_position_;
  document_->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(
      fake_mouse_move_event, /*coalesced_events=*/{}, /*predicted_events=*/{});
}

void MouseEventManager::NodeWillBeRemoved(Node& node) {
  element_under_mouse_.NodeWillBeRemoved(node);
}

void MouseEventManager::PseudoElementWillBeRemoved(
    PseudoElement& pseudo_element,
    Element& parent) {
  element_under_mouse_.PseudoElementWillBeRemoved(pseudo_element, parent);
}

}  // namespace mitto
