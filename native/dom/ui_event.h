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
// The UI Events specification's UIEvent, the base of the events that a
// person's input fires, with the window that it is in, a detail such as the
// count of clicks, and what its device can do.
//
// Upstream: third_party/blink/renderer/core/events/ui_event.h
// Upstream: third_party/blink/renderer/core/events/ui_event.cc

#ifndef MITTO_DOM_UI_EVENT_H_
#define MITTO_DOM_UI_EVENT_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSPseudoElement;
class InputDeviceCapabilities;
class Window;

class UIEvent : public Event {
 public:
  static UIEvent* Create(const std::u16string& type,
                         const bindings::UIEventInit& init);

  UIEvent(const std::u16string& type, const bindings::UIEventInit& init);
  ~UIEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Window* View() const;
  int32_t Detail() const { return detail_; }
  InputDeviceCapabilities* SourceCapabilities() const;
  virtual uint32_t Which() const;
  // The pseudo-element that a person's input hit, which no event has yet.
  CSSPseudoElement* PseudoTarget() const { return nullptr; }
  void InitUIEvent(const std::u16string& type,
                   bool bubbles,
                   bool cancelable,
                   Window* view,
                   int32_t detail);

  // Event:
  bool IsUIEvent() const final;

 private:
  cppgc::Member<Window> view_;
  int32_t detail_;
  cppgc::Member<InputDeviceCapabilities> source_capabilities_;
};

}  // namespace mitto

#endif  // MITTO_DOM_UI_EVENT_H_
