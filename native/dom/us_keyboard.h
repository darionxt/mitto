// Copyright 2013 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Michael Emmel mike.emmel@gmail.com. All rights reserved.
// Copyright (C) 2008, 2009 Google Inc.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES, LOSS OF USE, DATA, OR
// PROFITS, OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The keys of a US keyboard, as Chrome on Windows tells a page of them: for
// each one its KeyboardEvent.code, the key code that Windows gives it, and the
// character or the name that Windows' US layout makes of it. A Page's Machine
// has no other layout, and the Page program asks no system for its own.
//
// A key's number is its usage on the USB HID tables' keyboard page, with the
// page in the upper half, as Chromium's DomCode has it. The library checks the
// keys of a caller by the same table that the Page plays them by.
//
// Upstream: ui/events/keycodes/dom/dom_code_data.inc
// Upstream: ui/events/keycodes/dom_us_layout_data.h
// Upstream: ui/events/keycodes/keyboard_codes_posix.h
// Upstream: ui/events/keycodes/dom/keycode_converter.cc
// Upstream: ui/events/keycodes/platform_key_map_win.cc

#ifndef MITTO_DOM_US_KEYBOARD_H_
#define MITTO_DOM_US_KEYBOARD_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

namespace mitto {

// Windows' virtual key codes, which KeyboardEvent.keyCode gives, of the keys
// below. A Shift, Control or Alt key on the right of the keyboard has the code
// of its twin on the left, as Windows' messages have them. The letters and the
// digits have the code of their own capital letter and digit.
enum KeyboardCode : int {
  VKEY_UNKNOWN = 0,
  VKEY_BACK = 0x08,
  VKEY_TAB = 0x09,
  VKEY_CLEAR = 0x0C,
  VKEY_RETURN = 0x0D,
  VKEY_SHIFT = 0x10,
  VKEY_CONTROL = 0x11,
  VKEY_MENU = 0x12,
  VKEY_PAUSE = 0x13,
  VKEY_CAPITAL = 0x14,
  VKEY_ESCAPE = 0x1B,
  VKEY_SPACE = 0x20,
  VKEY_PRIOR = 0x21,
  VKEY_NEXT = 0x22,
  VKEY_END = 0x23,
  VKEY_HOME = 0x24,
  VKEY_LEFT = 0x25,
  VKEY_UP = 0x26,
  VKEY_RIGHT = 0x27,
  VKEY_DOWN = 0x28,
  VKEY_SNAPSHOT = 0x2C,
  VKEY_INSERT = 0x2D,
  VKEY_DELETE = 0x2E,
  VKEY_HELP = 0x2F,
  VKEY_0 = 0x30,
  VKEY_2 = 0x32,
  VKEY_6 = 0x36,
  VKEY_9 = 0x39,
  VKEY_A = 0x41,
  VKEY_C = 0x43,
  VKEY_V = 0x56,
  VKEY_X = 0x58,
  VKEY_Y = 0x59,
  VKEY_Z = 0x5A,
  VKEY_LWIN = 0x5B,
  VKEY_RWIN = 0x5C,
  VKEY_APPS = 0x5D,
  VKEY_NUMPAD0 = 0x60,
  VKEY_NUMPAD9 = 0x69,
  VKEY_MULTIPLY = 0x6A,
  VKEY_ADD = 0x6B,
  VKEY_SUBTRACT = 0x6D,
  VKEY_DECIMAL = 0x6E,
  VKEY_DIVIDE = 0x6F,
  VKEY_F1 = 0x70,
  VKEY_F10 = 0x79,
  VKEY_F24 = 0x87,
  VKEY_NUMLOCK = 0x90,
  VKEY_SCROLL = 0x91,
  VKEY_OEM_1 = 0xBA,
  VKEY_OEM_PLUS = 0xBB,
  VKEY_OEM_COMMA = 0xBC,
  VKEY_OEM_MINUS = 0xBD,
  VKEY_OEM_PERIOD = 0xBE,
  VKEY_OEM_2 = 0xBF,
  VKEY_OEM_3 = 0xC0,
  VKEY_OEM_4 = 0xDB,
  VKEY_OEM_5 = 0xDC,
  VKEY_OEM_6 = 0xDD,
  VKEY_OEM_7 = 0xDE,
  VKEY_OEM_102 = 0xE2,
};

// Where on the keyboard a key is that it has more than once.
enum class KeyLocation : uint8_t { kStandard, kLeft, kRight, kNumpad };

struct UsKey {
  // The usage, and KeyboardEvent.code.
  uint32_t usage;
  std::u16string_view code;
  KeyboardCode key_code;
  // KeyboardEvent.key of a key that has a name, and nothing for one whose key
  // is its character.
  std::u16string_view name;
  // The character that the key types, without and with Shift, or 0.
  char16_t character;
  char16_t shifted_character;
  KeyLocation location = KeyLocation::kStandard;
  // What a key of the numeric pad is while Num Lock is off.
  KeyboardCode navigation_key_code = VKEY_UNKNOWN;
  std::u16string_view navigation_name = {};
};

// The key of a usage, or null for one that no US keyboard has.
const UsKey* FindUsKey(uint32_t usage);

// The keys that are down as a character is made, and those that are locked.
struct KeyState {
  bool shift = false;
  bool control = false;
  bool alt = false;
  bool caps_lock = false;
  bool num_lock = false;
};

// Whether the key is one of the numeric pad's digits or its decimal point that
// is a key of navigation, as Num Lock is off or Shift is down with it on.
bool IsNavigationKey(const UsKey& key, const KeyState& state);

// KeyboardEvent.key of the key's keydown and keyup. Control and Alt change none
// of them, as the US layout has no AltGr.
std::u16string UsKeyName(const UsKey& key, const KeyState& state);

// The character of the message that Windows' TranslateMessage() posts behind
// that of a key which goes down, or nothing where it posts none. With Control
// down a letter gives a control character.
std::optional<char16_t> UsKeyCharacter(const UsKey& key, const KeyState& state);

// KeyboardEvent.key of a character, which is its own but for a few that have a
// name.
std::u16string CharacterKeyName(char32_t character);

// KeycodeConverter::IsDomKeyForModifier(), by a key's KeyboardEvent.key.
bool IsModifierKeyName(std::u16string_view name);

}  // namespace mitto

#endif  // MITTO_DOM_US_KEYBOARD_H_
