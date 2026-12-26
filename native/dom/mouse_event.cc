// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/mouse_event.h"

#include <cmath>
#include <optional>

#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_mouse_event.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/mouse_event_geometry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/window.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_conversions.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr uint16_t ButtonsBit(WebPointerProperties::Buttons button) {
  return static_cast<uint16_t>(button);
}

uint32_t ButtonsToWebInputEventModifiers(uint16_t buttons) {
  uint32_t modifiers = 0;
  if (buttons & ButtonsBit(WebPointerProperties::Buttons::kLeft)) {
    modifiers |= WebInputEvent::kLeftButtonDown;
  }
  if (buttons & ButtonsBit(WebPointerProperties::Buttons::kRight)) {
    modifiers |= WebInputEvent::kRightButtonDown;
  }
  if (buttons & ButtonsBit(WebPointerProperties::Buttons::kMiddle)) {
    modifiers |= WebInputEvent::kMiddleButtonDown;
  }
  if (buttons & ButtonsBit(WebPointerProperties::Buttons::kBack)) {
    modifiers |= WebInputEvent::kBackButtonDown;
  }
  if (buttons & ButtonsBit(WebPointerProperties::Buttons::kForward)) {
    modifiers |= WebInputEvent::kForwardButtonDown;
  }
  return modifiers;
}

// `view` where Blink has a LocalDOMWindow for it, or else null: Chrome has the
// frame of another site's window in another process than the script's, whose
// zoom and scroll offset nothing here may tell.
const Window* LocalWindow(const Window* view) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!view || !isolate || !isolate->InContext()) {
    return view;
  }
  const Window* const accessing =
      Window::From(isolate, isolate->GetCurrentContext());
  return !accessing || accessing == view ||
                 IsInSameProcess(accessing->Process(), view->Process())
             ? view
             : nullptr;
}

}  // namespace

// static
MouseEvent* MouseEvent::Create(const std::u16string& type,
                               const bindings::MouseEventInit& init) {
  // If we don't have a view, we'll have to get a fallback dom window in
  // order to properly account for device scale factor.
  const Window* fallback_window = nullptr;
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!init.view && isolate && isolate->InContext() &&
      ExecutionContext::Current().IsWindow()) {
    fallback_window = &Window::Current();
  }
  return bindings::MakeGarbageCollected<MouseEvent>(
      type, init, kRealOrIndistinguishable, fallback_window);
}

MouseEvent::MouseEvent(const std::u16string& type,
                       const bindings::MouseEventInit& init,
                       SyntheticEventType synthetic_event_type,
                       const Window* fallback_window)
    : UIEventWithKeyState(type, init),
      screen_x_(init.screen_x),
      screen_y_(init.screen_y),
      movement_x_(init.movement_x),
      movement_y_(init.movement_y),
      related_target_(init.related_target),
      button_(init.button),
      buttons_(init.buttons),
      synthetic_event_type_(synthetic_event_type) {
  InitCoordinates(init.client_x, init.client_y, fallback_window);
  modifiers_ |= ButtonsToWebInputEventModifiers(buttons_);
}

MouseEvent::~MouseEvent() = default;

const bindings::WrapperTypeInfo* MouseEvent::GetWrapperTypeInfo() const {
  return &bindings::V8MouseEvent::kWrapperTypeInfo;
}

void MouseEvent::Trace(cppgc::Visitor* visitor) const {
  UIEventWithKeyState::Trace(visitor);
  visitor->Trace(related_target_);
}

double MouseEvent::ScreenX() const {
  return std::floor(screen_x_);
}

double MouseEvent::ScreenY() const {
  return std::floor(screen_y_);
}

double MouseEvent::ClientX() const {
  return std::floor(client_x_);
}

double MouseEvent::ClientY() const {
  return std::floor(client_y_);
}

int16_t MouseEvent::Button() const {
  const std::u16string event_name = Type();
  if (button_ == -1 || event_name == u"mousemove" ||
      event_name == u"mouseleave" || event_name == u"mouseenter" ||
      event_name == u"mouseover" || event_name == u"mouseout") {
    return 0;
  }
  return button_;
}

EventTarget* MouseEvent::RelatedTarget() const {
  return related_target_.Get();
}

void MouseEvent::InitMouseEvent(const std::u16string& type,
                                bool bubbles,
                                bool cancelable,
                                Window* view,
                                int32_t detail,
                                int32_t screen_x,
                                int32_t screen_y,
                                int32_t client_x,
                                int32_t client_y,
                                bool ctrl_key,
                                bool alt_key,
                                bool shift_key,
                                bool meta_key,
                                uint16_t button,
                                EventTarget* related_target) {
  if (IsBeingDispatched()) {
    return;
  }
  InitModifiers(ctrl_key, alt_key, shift_key, meta_key);
  InitUIEvent(type, bubbles, cancelable, view, detail);
  screen_x_ = screen_x;
  screen_y_ = screen_y;
  button_ = static_cast<int16_t>(button);
  buttons_ = 0;
  related_target_ = related_target;
  InitCoordinates(client_x, client_y);
}

double MouseEvent::PageX() const {
  return std::floor(page_x_);
}

double MouseEvent::PageY() const {
  return std::floor(page_y_);
}

double MouseEvent::OffsetX() const {
  if (!HasPosition()) {
    return 0;
  }
  EnsureRelativePosition();
  return std::round(offset_x_);
}

double MouseEvent::OffsetY() const {
  if (!HasPosition()) {
    return 0;
  }
  EnsureRelativePosition();
  return std::round(offset_y_);
}

Node* MouseEvent::FromElement() const {
  // MSIE extension - "object from which activation or the mouse pointer is
  // exiting during the event" (huh?)
  EventTarget* const target = Type() == u"mouseout" || Type() == u"mouseleave"
                                  ? Target()
                                  : RelatedTarget();
  return target ? target->ToNode() : nullptr;
}

Node* MouseEvent::ToElement() const {
  // MSIE extension - "the object toward which the user is moving the mouse
  // pointer"
  EventTarget* const target = Type() == u"mouseout" || Type() == u"mouseleave"
                                  ? RelatedTarget()
                                  : Target();
  return target ? target->ToNode() : nullptr;
}

int32_t MouseEvent::LayerX() const {
  EnsureRelativePosition();
  return base::saturated_cast<int32_t>(std::floor(layer_location_.x()));
}

int32_t MouseEvent::LayerY() const {
  EnsureRelativePosition();
  return base::saturated_cast<int32_t>(std::floor(layer_location_.y()));
}

bool MouseEvent::IsLeftButton() const {
  return Button() == static_cast<int16_t>(WebPointerProperties::Button::kLeft);
}

bool MouseEvent::IsLinkClickButton() const {
  const int16_t button = Button();
  return button == static_cast<int16_t>(WebPointerProperties::Button::kLeft) ||
         button == static_cast<int16_t>(WebPointerProperties::Button::kMiddle);
}

// static
bool MouseEvent::IsLinkClick(const Event& event) {
  return (event.Type() == u"click" || event.Type() == u"auxclick") &&
         event.IsMouseEvent() &&
         static_cast<const MouseEvent&>(event).IsLinkClickButton();
}

void MouseEvent::InitCoordinates(double client_x,
                                 double client_y,
                                 const Window* fallback_window) {
  client_x_ = client_x;
  client_y_ = client_y;
  page_x_ = client_x;
  page_y_ = client_y;

  const Window* const view = LocalWindow(View());
  const float zoom_factor = LayoutZoomFactor(view ? view : fallback_window);
  if (view && view->GetFrame()) {
    // Adjust page_x_ and page_y_ by layout viewport scroll offset.
    const gfx::Vector2d scroll_offset =
        gfx::ToRoundedVector2d(LayoutViewportScrollOffset(*view->Document()));
    page_x_ += scroll_offset.x() / zoom_factor;
    page_y_ += scroll_offset.y() / zoom_factor;
  }

  // It is not an API value. It's in layout space.
  absolute_location_ = gfx::PointF(client_x, client_y);
  absolute_location_.Scale(zoom_factor);

  // Correct values of the following are computed lazily, see
  // EnsureRelativePosition().
  offset_x_ = page_x_;
  offset_y_ = page_y_;
  layer_location_ = gfx::PointF(page_x_, page_y_);

  has_cached_relative_position_ = false;
}

// static
uint16_t MouseEvent::WebInputEventModifiersToButtons(uint32_t modifiers) {
  uint16_t buttons = 0;
  if (modifiers & WebInputEvent::kLeftButtonDown) {
    buttons |= ButtonsBit(WebPointerProperties::Buttons::kLeft);
  }
  if (modifiers & WebInputEvent::kRightButtonDown) {
    buttons |= ButtonsBit(WebPointerProperties::Buttons::kRight);
  }
  if (modifiers & WebInputEvent::kMiddleButtonDown) {
    buttons |= ButtonsBit(WebPointerProperties::Buttons::kMiddle);
  }
  if (modifiers & WebInputEvent::kBackButtonDown) {
    buttons |= ButtonsBit(WebPointerProperties::Buttons::kBack);
  }
  if (modifiers & WebInputEvent::kForwardButtonDown) {
    buttons |= ButtonsBit(WebPointerProperties::Buttons::kForward);
  }
  return buttons;
}

uint32_t MouseEvent::Which() const {
  // For the DOM, the return values for left, middle and right mouse buttons are
  // 0, 1, 2, respectively.
  // For the Netscape "which" property, the return values for left, middle and
  // right mouse buttons are 1, 2, 3, respectively.
  // So we must add 1.
  return static_cast<uint32_t>(button_ + 1);
}

bool MouseEvent::IsMouseEvent() const {
  return true;
}

void MouseEvent::SetRelatedTarget(EventTarget* target) {
  related_target_ = target;
}

DispatchEventResult MouseEvent::DispatchEvent(EventDispatcher& dispatcher) {
  GetEventPath()->AdjustForRelatedTarget(dispatcher.GetNode(), RelatedTarget());

  const bool is_click = Type() == u"click";

  if (!IsTrusted()) {
    return dispatcher.Dispatch();
  }

  if (is_click || Type() == u"mousedown" || Type() == u"mouseup" ||
      Type() == u"dblclick") {
    GetEventPath()->AdjustForDisabledFormControl();
  }

  // The dispatch may clear it.
  EventTarget* const related_target = RelatedTarget();

  const DispatchEventResult dispatch_result = dispatcher.Dispatch();

  if (!is_click || Detail() != 2) {
    return dispatch_result;
  }

  // Special case: If it's a double click event, we also send the dblclick
  // event. This is not part of the DOM specs, but is used for compatibility
  // with the ondblclick="" attribute. This is treated as a separate event in
  // other DOM-compliant browsers like Firefox, and so we do the same.
  bindings::MouseEventInit init;
  init.bubbles = Bubbles();
  init.cancelable = Cancelable();
  init.composed = Composed();
  init.view = View();
  init.detail = Detail();
  init.screen_x = ScreenX();
  init.screen_y = ScreenY();
  init.client_x = ClientX();
  init.client_y = ClientY();
  init.button = Button();
  init.buttons = Buttons();
  init.related_target = related_target;
  init.source_capabilities = SourceCapabilities();
  MouseEvent* const double_click_event = Create(u"dblclick", init);
  double_click_event->modifiers_ = GetModifiers();

  // Inherit the trusted status from the original event.
  double_click_event->SetTrusted(IsTrusted());
  if (DefaultHandled()) {
    double_click_event->SetDefaultHandled();
  }
  const DispatchEventResult double_click_dispatch_result =
      EventDispatcher::DispatchEvent(dispatcher.GetNode(), *double_click_event);
  if (double_click_dispatch_result != DispatchEventResult::kNotCanceled) {
    return double_click_dispatch_result;
  }
  return dispatch_result;
}

void MouseEvent::ReceivedTarget() {
  has_cached_relative_position_ = false;
}

void MouseEvent::EnsureRelativePosition() const {
  // Blink's ComputeRelativePosition().
  EventTarget* const target = Target();
  Node* const target_node = target ? target->ToNode() : nullptr;
  if (has_cached_relative_position_ || !target_node) {
    return;
  }

  // Compute coordinates that are based on the target.
  const Window* const view = LocalWindow(View());
  const float zoom_factor =
      LayoutZoomFactor(view ? view : target_node->GetDocument().DefaultView());
  const std::optional<gfx::PointF> offset =
      MouseEventOffsetInTarget(*target_node, absolute_location_, zoom_factor);
  offset_x_ = offset ? offset->x() : page_x_;
  offset_y_ = offset ? offset->y() : page_y_;
  const gfx::PointF page_point(page_x_, page_y_);
  layer_location_ =
      MouseEventLocationInLayer(*target_node, page_point, zoom_factor)
          .value_or(page_point);
  has_cached_relative_position_ = true;
}

}  // namespace mitto
