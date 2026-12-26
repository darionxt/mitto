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

#include "mitto/dom/ui_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_ui_event.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
UIEvent* UIEvent::Create(const std::u16string& type,
                         const bindings::UIEventInit& init) {
  return bindings::MakeGarbageCollected<UIEvent>(type, init);
}

UIEvent::UIEvent(const std::u16string& type, const bindings::UIEventInit& init)
    : Event(type, init),
      view_(init.view),
      detail_(init.detail),
      source_capabilities_(init.source_capabilities) {}

UIEvent::~UIEvent() = default;

const bindings::WrapperTypeInfo* UIEvent::GetWrapperTypeInfo() const {
  return &bindings::V8UIEvent::kWrapperTypeInfo;
}

void UIEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(view_);
  visitor->Trace(source_capabilities_);
}

Window* UIEvent::View() const {
  return view_.Get();
}

InputDeviceCapabilities* UIEvent::SourceCapabilities() const {
  return source_capabilities_.Get();
}

uint32_t UIEvent::Which() const {
  return 0;
}

void UIEvent::InitUIEvent(const std::u16string& type,
                          bool bubbles,
                          bool cancelable,
                          Window* view,
                          int32_t detail) {
  if (IsBeingDispatched()) {
    return;
  }
  InitEvent(type, bubbles, cancelable);
  view_ = view;
  detail_ = detail;
  source_capabilities_ = nullptr;
}

bool UIEvent::IsUIEvent() const {
  return true;
}

}  // namespace mitto
