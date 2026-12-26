// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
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

#include "mitto/dom/keyboard_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_keyboard_event.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/window.h"

namespace mitto {
namespace {

const char16_t* EventTypeForKeyboardEventType(WebKeyboardEvent::Type type) {
  switch (type) {
    case WebKeyboardEvent::Type::kKeyUp:
      return u"keyup";
    case WebKeyboardEvent::Type::kRawKeyDown:
      return u"keydown";
    case WebKeyboardEvent::Type::kChar:
      return u"keypress";
  }
}

KeyboardEvent::KeyLocationCode GetKeyLocationCode(const WebKeyboardEvent& key) {
  if (key.modifiers & WebInputEvent::kIsKeyPad) {
    return KeyboardEvent::kDomKeyLocationNumpad;
  }
  if (key.modifiers & WebInputEvent::kIsLeft) {
    return KeyboardEvent::kDomKeyLocationLeft;
  }
  if (key.modifiers & WebInputEvent::kIsRight) {
    return KeyboardEvent::kDomKeyLocationRight;
  }
  return KeyboardEvent::kDomKeyLocationStandard;
}

}  // namespace

// static
KeyboardEvent* KeyboardEvent::Create(const std::u16string& type,
                                     const bindings::KeyboardEventInit& init) {
  return bindings::MakeGarbageCollected<KeyboardEvent>(type, init);
}

KeyboardEvent::KeyboardEvent(const std::u16string& type,
                             const bindings::KeyboardEventInit& init)
    : UIEventWithKeyState(type, init),
      code_(init.code),
      key_(init.key),
      location_(init.location),
      is_composing_(init.is_composing),
      char_code_(init.char_code),
      key_code_(init.key_code) {
  if (init.repeat) {
    modifiers_ |= WebInputEvent::kIsAutoRepeat;
  }
  InitLocationModifiers(init.location);
}

// static
KeyboardEvent* KeyboardEvent::Create(const WebKeyboardEvent& key,
                                     Window& window) {
  bindings::UIEventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.composed = true;
  init.view = &window;
  init.source_capabilities =
      window.GetInputDeviceCapabilities()->FiresTouchEvents(false);
  auto* const event = bindings::MakeGarbageCollected<KeyboardEvent>(
      EventTypeForKeyboardEventType(key.type), init, key);
  event->SetTrusted(true);
  return event;
}

KeyboardEvent::KeyboardEvent(const std::u16string& type,
                             const bindings::UIEventInit& init,
                             const WebKeyboardEvent& key)
    : UIEventWithKeyState(type, init, key.modifiers, key.time_stamp),
      code_(key.code),
      key_(key.key),
      location_(GetKeyLocationCode(key)),
      is_composing_(false),
      // Firefox: 0 for keydown/keyup events, character code for keypress
      // We match Firefox
      char_code_(key.type == WebKeyboardEvent::Type::kChar && !key.text.empty()
                     ? key.text[0]
                     : 0),
      key_code_(key.type == WebKeyboardEvent::Type::kChar
                    ? char_code_
                    : static_cast<uint32_t>(key.windows_key_code)),
      text_(key.text) {
  InitLocationModifiers(location_);
}

KeyboardEvent::~KeyboardEvent() = default;

const bindings::WrapperTypeInfo* KeyboardEvent::GetWrapperTypeInfo() const {
  return &bindings::V8KeyboardEvent::kWrapperTypeInfo;
}

int32_t KeyboardEvent::CharCode() const {
  return static_cast<int32_t>(char_code_);
}

int32_t KeyboardEvent::KeyCode() const {
  return static_cast<int32_t>(key_code_);
}

void KeyboardEvent::InitKeyboardEvent(const std::u16string& type,
                                      bool bubbles,
                                      bool cancelable,
                                      Window* view,
                                      const std::u16string& key_identifier,
                                      uint32_t location,
                                      bool ctrl_key,
                                      bool alt_key,
                                      bool shift_key,
                                      bool meta_key) {
  if (IsBeingDispatched()) {
    return;
  }
  InitUIEvent(type, bubbles, cancelable, view, 0);
  location_ = location;
  InitModifiers(ctrl_key, alt_key, shift_key, meta_key);
  InitLocationModifiers(location);
}

uint32_t KeyboardEvent::Which() const {
  // Netscape's "which" returns a virtual key code for keydown and keyup, and a
  // character code for keypress.  That's exactly what IE's "keyCode" returns.
  // So they are the same for keyboard events.
  return key_code_;
}

bool KeyboardEvent::IsEnterKeyKeydownEvent(const Event& event) {
  if (event.Type() != u"keydown" || !event.IsKeyboardEvent()) {
    return false;
  }
  const auto& keyboard_event = static_cast<const KeyboardEvent&>(event);
  return keyboard_event.Key() == u"Enter" && !keyboard_event.Repeat();
}

bool KeyboardEvent::IsKeyboardEvent() const {
  return true;
}

void KeyboardEvent::InitLocationModifiers(uint32_t location) {
  switch (location) {
    case kDomKeyLocationNumpad:
      modifiers_ |= WebInputEvent::kIsKeyPad;
      break;
    case kDomKeyLocationLeft:
      modifiers_ |= WebInputEvent::kIsLeft;
      break;
    case kDomKeyLocationRight:
      modifiers_ |= WebInputEvent::kIsRight;
      break;
  }
}

}  // namespace mitto
