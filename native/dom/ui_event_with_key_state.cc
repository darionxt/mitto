// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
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

#include "mitto/dom/ui_event_with_key_state.h"

#include <string_view>

#include "mitto/dom/window.h"

namespace mitto {

UIEventWithKeyState::UIEventWithKeyState(
    const std::u16string& type,
    const bindings::EventModifierInit& init)
    : UIEvent(type, init) {
  InitModifiers(init.ctrl_key, init.alt_key, init.shift_key, init.meta_key);
  if (init.modifier_alt_graph) {
    modifiers_ |= WebInputEvent::kAltGrKey;
  }
  if (init.modifier_fn) {
    modifiers_ |= WebInputEvent::kFnKey;
  }
  if (init.modifier_caps_lock) {
    modifiers_ |= WebInputEvent::kCapsLockOn;
  }
  if (init.modifier_scroll_lock) {
    modifiers_ |= WebInputEvent::kScrollLockOn;
  }
  if (init.modifier_num_lock) {
    modifiers_ |= WebInputEvent::kNumLockOn;
  }
  if (init.modifier_symbol) {
    modifiers_ |= WebInputEvent::kSymbolKey;
  }
}

UIEventWithKeyState::UIEventWithKeyState(const std::u16string& type,
                                         const bindings::UIEventInit& init,
                                         uint32_t modifiers,
                                         base::TimeTicks platform_time_stamp)
    : UIEvent(type, init), modifiers_(modifiers) {
  SetPlatformTimeStamp(platform_time_stamp);
}

UIEventWithKeyState::~UIEventWithKeyState() = default;

// static
void UIEventWithKeyState::SetFromWebInputEventModifiers(
    bindings::EventModifierInit& init,
    uint32_t modifiers) {
  if (modifiers & WebInputEvent::kControlKey) {
    init.ctrl_key = true;
  }
  if (modifiers & WebInputEvent::kShiftKey) {
    init.shift_key = true;
  }
  if (modifiers & WebInputEvent::kAltKey) {
    init.alt_key = true;
  }
  if (modifiers & WebInputEvent::kMetaKey) {
    init.meta_key = true;
  }
  if (modifiers & WebInputEvent::kAltGrKey) {
    init.modifier_alt_graph = true;
  }
  if (modifiers & WebInputEvent::kFnKey) {
    init.modifier_fn = true;
  }
  if (modifiers & WebInputEvent::kCapsLockOn) {
    init.modifier_caps_lock = true;
  }
  if (modifiers & WebInputEvent::kScrollLockOn) {
    init.modifier_scroll_lock = true;
  }
  if (modifiers & WebInputEvent::kNumLockOn) {
    init.modifier_num_lock = true;
  }
  if (modifiers & WebInputEvent::kSymbolKey) {
    init.modifier_symbol = true;
  }
}

bool UIEventWithKeyState::GetModifierState(
    const std::u16string& key_identifier) const {
  // The key of the platform's shortcuts, which Blink's build decides and here
  // the Machine that the page sees.
  if (key_identifier == u"Accel") {
    const bool mac = Window::Current().Start().navigator.platform == "MacIntel";
    return modifiers_ &
           (mac ? WebInputEvent::kMetaKey : WebInputEvent::kControlKey);
  }

  struct Identifier {
    std::u16string_view identifier;
    WebInputEvent::Modifiers mask;
  };
  static constexpr Identifier kIdentifiers[] = {
      {u"Shift", WebInputEvent::kShiftKey},
      {u"Control", WebInputEvent::kControlKey},
      {u"Alt", WebInputEvent::kAltKey},
      {u"Meta", WebInputEvent::kMetaKey},
      {u"AltGraph", WebInputEvent::kAltGrKey},
      {u"Fn", WebInputEvent::kFnKey},
      {u"CapsLock", WebInputEvent::kCapsLockOn},
      {u"ScrollLock", WebInputEvent::kScrollLockOn},
      {u"NumLock", WebInputEvent::kNumLockOn},
      {u"Symbol", WebInputEvent::kSymbolKey},
  };
  for (const Identifier& identifier : kIdentifiers) {
    if (key_identifier == identifier.identifier) {
      return modifiers_ & identifier.mask;
    }
  }
  return false;
}

void UIEventWithKeyState::InitModifiers(bool ctrl_key,
                                        bool alt_key,
                                        bool shift_key,
                                        bool meta_key) {
  modifiers_ = WebInputEvent::kNoModifiers;
  if (ctrl_key) {
    modifiers_ |= WebInputEvent::kControlKey;
  }
  if (alt_key) {
    modifiers_ |= WebInputEvent::kAltKey;
  }
  if (shift_key) {
    modifiers_ |= WebInputEvent::kShiftKey;
  }
  if (meta_key) {
    modifiers_ |= WebInputEvent::kMetaKey;
  }
}

const UIEventWithKeyState* FindEventWithKeyState(const Event* event) {
  for (const Event* e = event; e; e = e->UnderlyingEvent()) {
    if (e->IsKeyboardEvent() || e->IsMouseEvent() || e->IsPointerEvent()) {
      return static_cast<const UIEventWithKeyState*>(e);
    }
  }
  return nullptr;
}

}  // namespace mitto
