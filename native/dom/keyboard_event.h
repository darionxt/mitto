// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// The UI Events specification's KeyboardEvent, with the legacy members that
// give a key or a character by its number.
//
// Upstream: third_party/blink/renderer/core/events/keyboard_event.h
// Upstream: third_party/blink/renderer/core/events/keyboard_event.cc

#ifndef MITTO_DOM_KEYBOARD_EVENT_H_
#define MITTO_DOM_KEYBOARD_EVENT_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/web_keyboard_event.h"

namespace mitto {

class Window;

class KeyboardEvent final : public UIEventWithKeyState {
 public:
  enum KeyLocationCode : uint32_t {
    kDomKeyLocationStandard = 0x00,
    kDomKeyLocationLeft = 0x01,
    kDomKeyLocationRight = 0x02,
    kDomKeyLocationNumpad = 0x03,
  };

  static KeyboardEvent* Create(const std::u16string& type,
                               const bindings::KeyboardEventInit& init);
  // The event of a key that the user pressed, which is trusted, in `window`.
  static KeyboardEvent* Create(const WebKeyboardEvent& key, Window& window);
  // Whether `event` is the keydown of Enter, but not one of its repeats.
  static bool IsEnterKeyKeydownEvent(const Event& event);

  KeyboardEvent(const std::u16string& type,
                const bindings::KeyboardEventInit& init);
  KeyboardEvent(const std::u16string& type,
                const bindings::UIEventInit& init,
                const WebKeyboardEvent& key);
  ~KeyboardEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  const std::u16string& Key() const { return key_; }
  const std::u16string& Code() const { return code_; }
  uint32_t Location() const { return location_; }
  bool Repeat() const { return modifiers_ & WebInputEvent::kIsAutoRepeat; }
  bool IsComposing() const { return is_composing_; }
  // The character code for keypress, 0 for keydown and keyup.
  int32_t CharCode() const;
  // The key code for keydown and keyup, the character for keypress.
  int32_t KeyCode() const;
  void InitKeyboardEvent(const std::u16string& type,
                         bool bubbles,
                         bool cancelable,
                         Window* view,
                         const std::u16string& key_identifier,
                         uint32_t location,
                         bool ctrl_key,
                         bool alt_key,
                         bool shift_key,
                         bool meta_key);

  // What a key that the user pressed types, for its keypress. Empty for each
  // other event.
  const std::u16string& Text() const { return text_; }

  // UIEvent:
  uint32_t Which() const override;

  // Event:
  bool IsKeyboardEvent() const override;

 private:
  void InitLocationModifiers(uint32_t location);

  std::u16string code_;
  std::u16string key_;
  uint32_t location_;
  bool is_composing_;
  uint32_t char_code_;
  uint32_t key_code_;
  std::u16string text_;
};

}  // namespace mitto

#endif  // MITTO_DOM_KEYBOARD_EVENT_H_
