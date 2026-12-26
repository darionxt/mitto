// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A key's event as Chrome's browser process sends it to the renderer, which
// makes a KeyboardEvent of it: Blink's WebKeyboardEvent, with the code and the
// key as the page reads them in place of the browser's numbers for them.
//
// Upstream: third_party/blink/public/common/input/web_keyboard_event.h

#ifndef MITTO_DOM_WEB_KEYBOARD_EVENT_H_
#define MITTO_DOM_WEB_KEYBOARD_EVENT_H_

#include <stdint.h>

#include <string>

#include "base/time/time.h"
#include "mitto/dom/web_input_event.h"

namespace mitto {

struct WebKeyboardEvent {
  // Of the types of WebInputEvent, those that Windows' messages for a key
  // become: WM_KEYDOWN and WM_SYSKEYDOWN, WM_KEYUP and WM_SYSKEYUP, WM_CHAR
  // and WM_SYSCHAR.
  enum class Type { kRawKeyDown, kKeyUp, kChar };

  // Whether a page gets a keypress for a kChar: not for the characters of the
  // Backspace and Escape keys, nor for the same ones that Control gives H and
  // [.
  bool IsCharacterKey() const {
    return windows_key_code != 0x08 && windows_key_code != 0x1B;
  }

  Type type = Type::kRawKeyDown;
  // The bits of WebInputEvent::Modifiers.
  uint32_t modifiers = WebInputEvent::kNoModifiers;
  base::TimeTicks time_stamp;
  // Windows' virtual key code, or for a kChar the character.
  int windows_key_code = 0;
  // Whether the message was one of the WM_SYS ones, as with Alt down.
  bool is_system_key = false;
  // KeyboardEvent's code and key.
  std::u16string code;
  std::u16string key;
  // The character of a kChar.
  std::u16string text;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_KEYBOARD_EVENT_H_
