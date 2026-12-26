// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
//
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The UI Events specification's MouseEvent, with CSSOM View's members that
// give its place from the page, its target and its target's layer.
//
// Its coordinates are CSS pixels, which Blink keeps free of the browser's
// zoom. Those from the target are worked out when a script first reads them
// for that target, since they need the target's document laid out.
//
// Upstream: third_party/blink/renderer/core/events/mouse_event.h
// Upstream: third_party/blink/renderer/core/events/mouse_event.cc
// Upstream: third_party/blink/renderer/core/html/anchor_element_utils.cc

#ifndef MITTO_DOM_MOUSE_EVENT_H_
#define MITTO_DOM_MOUSE_EVENT_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Node;
class Window;

class MouseEvent : public UIEventWithKeyState {
 public:
  enum SyntheticEventType {
    // Real mouse input events or synthetic events that behave just like real
    // events
    kRealOrIndistinguishable,
    // Synthetic mouse events generated without a position, for example those
    // generated from keyboard input.
    kPositionless,
  };

  static MouseEvent* Create(const std::u16string& type,
                            const bindings::MouseEventInit& init);

  // `fallback_window` is the window whose zoom counts where `init` has no
  // view.
  MouseEvent(const std::u16string& type,
             const bindings::MouseEventInit& init,
             SyntheticEventType synthetic_event_type = kRealOrIndistinguishable,
             const Window* fallback_window = nullptr);
  ~MouseEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  virtual double ScreenX() const;
  virtual double ScreenY() const;
  virtual double ClientX() const;
  virtual double ClientY() const;
  virtual int16_t Button() const;
  uint16_t Buttons() const { return buttons_; }
  // Event's too, as a dispatch retargets it.
  EventTarget* RelatedTarget() const override;
  void InitMouseEvent(const std::u16string& type,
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
                      EventTarget* related_target);
  virtual double PageX() const;
  virtual double PageY() const;
  double X() const { return ClientX(); }
  double Y() const { return ClientY(); }
  virtual double OffsetX() const;
  virtual double OffsetY() const;
  int32_t MovementX() const { return movement_x_; }
  int32_t MovementY() const { return movement_y_; }
  virtual Node* FromElement() const;
  virtual Node* ToElement() const;
  int32_t LayerX() const;
  int32_t LayerY() const;

  // Whether Button() is the left one, and whether it can click a link.
  bool IsLeftButton() const;
  bool IsLinkClickButton() const;
  // AnchorElementUtils::IsLinkClick(): whether `event` is a click, or an
  // auxclick, of a button that can click a link.
  static bool IsLinkClick(const Event& event);
  // False for the click that no mouse made, as click() fires.
  bool HasPosition() const {
    return synthetic_event_type_ != SyntheticEventType::kPositionless;
  }
  // Puts the event at a place of the viewport, in the zoom of its view, or of
  // `fallback_window` if it has none.
  void InitCoordinates(double client_x,
                       double client_y,
                       const Window* fallback_window = nullptr);

  // The value of Buttons() for the buttons of WebInputEvent::Modifiers.
  static uint16_t WebInputEventModifiersToButtons(uint32_t modifiers);

  // UIEvent:
  uint32_t Which() const override;

  // Event:
  bool IsMouseEvent() const override;
  void SetRelatedTarget(EventTarget* target) override;
  DispatchEventResult DispatchEvent(EventDispatcher& dispatcher) override;

 protected:
  // Event:
  void ReceivedTarget() override;

  int16_t RawButton() const { return button_; }
  // Works out where the event is from its target, if it has not since the
  // event was given it.
  void EnsureRelativePosition() const;

  // These values are exposed via DOM APIs and are invariant under zooming.
  double screen_x_;
  double screen_y_;
  double client_x_ = 0;
  double client_y_ = 0;
  double page_x_ = 0;
  double page_y_ = 0;
  mutable double offset_x_ = 0;
  mutable double offset_y_ = 0;

 private:
  int32_t movement_x_;
  int32_t movement_y_;
  // Where it is in the viewport, in layout's units.
  gfx::PointF absolute_location_;
  mutable gfx::PointF layer_location_;
  mutable bool has_cached_relative_position_ = false;
  cppgc::Member<EventTarget> related_target_;
  int16_t button_;
  uint16_t buttons_;
  SyntheticEventType synthetic_event_type_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MOUSE_EVENT_H_
