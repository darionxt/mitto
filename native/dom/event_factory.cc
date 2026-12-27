// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/event_factory.h"

#include <string>
#include <string_view>

#include "base/memory/raw_ptr_exclusion.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/interfaces_without_class.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "mitto/dom/before_unload_event.h"
#include "mitto/dom/composition_event.h"
#include "mitto/dom/custom_event.h"
#include "mitto/dom/drag_event.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focus_event.h"
#include "mitto/dom/hash_change_event.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/message_event.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/objects_behind.h"
#include "mitto/dom/storage_event.h"
#include "mitto/dom/text_event.h"
#include "mitto/dom/transition_event.h"
#include "mitto/dom/ui_event.h"

namespace mitto {

namespace {

// An interface that the factories take, by one of its names: one with a class
// makes its event with `create`, and one without is an Event behind a wrapper
// of `interface`.
struct EventInterfaceName {
  std::u16string_view name;
  Event* (*create)();
  // RAW_PTR_EXCLUSION: #global-scope, as in WrapperTypeInfo.
  RAW_PTR_EXCLUSION const bindings::WrapperTypeInfo* interface;
};

Event* CreateEvent() {
  return Event::Create(u"", bindings::EventInit());
}

Event* CreateCustomEvent() {
  return CustomEvent::Create(u"", bindings::CustomEventInit());
}

Event* CreateMessageEvent() {
  return bindings::MakeGarbageCollected<MessageEvent>(
      u"", bindings::MessageEventInit());
}

Event* CreateHashChangeEvent() {
  return HashChangeEvent::Create(u"", bindings::HashChangeEventInit());
}

Event* CreateStorageEvent() {
  return StorageEvent::Create(u"", bindings::StorageEventInit());
}

Event* CreateBeforeUnloadEvent() {
  return bindings::MakeGarbageCollected<BeforeUnloadEvent>(
      u"", bindings::EventInit());
}

Event* CreateUIEvent() {
  return UIEvent::Create(u"", bindings::UIEventInit());
}

Event* CreateKeyboardEvent() {
  return KeyboardEvent::Create(u"", bindings::KeyboardEventInit());
}

Event* CreateMouseEvent() {
  return MouseEvent::Create(u"", bindings::MouseEventInit());
}

Event* CreateCompositionEvent() {
  return CompositionEvent::Create(u"", bindings::CompositionEventInit());
}

Event* CreateDragEvent() {
  return DragEvent::Create(u"", bindings::DragEventInit());
}

Event* CreateFocusEvent() {
  return FocusEvent::Create(u"", bindings::FocusEventInit());
}

Event* CreateTextEvent() {
  return TextEvent::Create();
}

Event* CreateTransitionEvent() {
  return TransitionEvent::Create(u"", bindings::TransitionEventInit());
}

// The names of make_event_factory.py's four lists that name an event
// interface of core or modules, or an alias of event_interface_aliases.json5,
// with RemoveNonAllowlistedCreateEvent stable in the Engine Release, which
// leaves out the list of create_event_removed_by_flag(): AnimationEvent,
// CloseEvent, ErrorEvent, IDBVersionChangeEvent, PageTransitionEvent,
// PopStateEvent, TrackEvent, WebGLContextEvent and WheelEvent. None of them
// is behind a runtime-enabled feature.
constexpr EventInterfaceName kEventInterfaceNames[] = {
    // create_event_ignore_case_list()
    {u"Event", &CreateEvent, nullptr},
    {u"Events", &CreateEvent, nullptr},
    {u"HTMLEvents", &CreateEvent, nullptr},
    {u"UIEvent", &CreateUIEvent, nullptr},
    {u"UIEvents", &CreateUIEvent, nullptr},
    {u"CustomEvent", &CreateCustomEvent, nullptr},
    {u"KeyboardEvent", &CreateKeyboardEvent, nullptr},
    {u"MessageEvent", &CreateMessageEvent, nullptr},
    {u"MouseEvent", &CreateMouseEvent, nullptr},
    {u"MouseEvents", &CreateMouseEvent, nullptr},
    {u"TouchEvent", nullptr, &bindings::V8TouchEvent::kWrapperTypeInfo},
    // create_event_ignore_case_and_measure_list()
    {u"BeforeUnloadEvent", &CreateBeforeUnloadEvent, nullptr},
    {u"CompositionEvent", &CreateCompositionEvent, nullptr},
    {u"DeviceMotionEvent", nullptr,
     &bindings::V8DeviceMotionEvent::kWrapperTypeInfo},
    {u"DeviceOrientationEvent", nullptr,
     &bindings::V8DeviceOrientationEvent::kWrapperTypeInfo},
    {u"DragEvent", &CreateDragEvent, nullptr},
    {u"FocusEvent", &CreateFocusEvent, nullptr},
    {u"HashChangeEvent", &CreateHashChangeEvent, nullptr},
    {u"StorageEvent", &CreateStorageEvent, nullptr},
    {u"SVGEvents", &CreateEvent, nullptr},
    {u"TextEvent", &CreateTextEvent, nullptr},
    // create_event_deprecated()
    {u"KeyboardEvents", &CreateKeyboardEvent, nullptr},
    {u"TransitionEvent", &CreateTransitionEvent, nullptr},
};

}  // namespace

Event* CreateEventOfInterfaceName(const std::u16string& name) {
  for (const EventInterfaceName& entry : kEventInterfaceNames) {
    if (!base::EqualsCaseInsensitiveASCII(name, entry.name)) {
      continue;
    }
    Event* const event = entry.create
                             ? entry.create()
                             : CreateEventOfInterface(*entry.interface);
    event->SetUninitialized();
    return event;
  }
  return nullptr;
}

}  // namespace mitto
