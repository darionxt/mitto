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

#include "mitto/dom/us_keyboard.h"

#include <algorithm>
#include <iterator>

#include "base/strings/utf_string_conversion_utils.h"

namespace mitto {
namespace {

// The code of a letter's or a digit's key, by its unshifted capital.
constexpr KeyboardCode VirtualKey(char character) {
  return static_cast<KeyboardCode>(character);
}

constexpr KeyboardCode FunctionKey(int number) {
  return static_cast<KeyboardCode>(VKEY_F1 + number - 1);
}

constexpr KeyboardCode NumpadKey(int digit) {
  return static_cast<KeyboardCode>(VKEY_NUMPAD0 + digit);
}

// By usage. The characters are those of Windows' US layout, which gives
// IntlBackslash the ones of Backslash, where Chromium's own table, that no
// Chrome on Windows reads for a key of its keyboard, has < and >.
constexpr UsKey kKeys[] = {
    {0x070004, u"KeyA", VKEY_A, {}, u'a', u'A'},
    {0x070005, u"KeyB", VirtualKey('B'), {}, u'b', u'B'},
    {0x070006, u"KeyC", VirtualKey('C'), {}, u'c', u'C'},
    {0x070007, u"KeyD", VirtualKey('D'), {}, u'd', u'D'},
    {0x070008, u"KeyE", VirtualKey('E'), {}, u'e', u'E'},
    {0x070009, u"KeyF", VirtualKey('F'), {}, u'f', u'F'},
    {0x07000A, u"KeyG", VirtualKey('G'), {}, u'g', u'G'},
    {0x07000B, u"KeyH", VirtualKey('H'), {}, u'h', u'H'},
    {0x07000C, u"KeyI", VirtualKey('I'), {}, u'i', u'I'},
    {0x07000D, u"KeyJ", VirtualKey('J'), {}, u'j', u'J'},
    {0x07000E, u"KeyK", VirtualKey('K'), {}, u'k', u'K'},
    {0x07000F, u"KeyL", VirtualKey('L'), {}, u'l', u'L'},
    {0x070010, u"KeyM", VirtualKey('M'), {}, u'm', u'M'},
    {0x070011, u"KeyN", VirtualKey('N'), {}, u'n', u'N'},
    {0x070012, u"KeyO", VirtualKey('O'), {}, u'o', u'O'},
    {0x070013, u"KeyP", VirtualKey('P'), {}, u'p', u'P'},
    {0x070014, u"KeyQ", VirtualKey('Q'), {}, u'q', u'Q'},
    {0x070015, u"KeyR", VirtualKey('R'), {}, u'r', u'R'},
    {0x070016, u"KeyS", VirtualKey('S'), {}, u's', u'S'},
    {0x070017, u"KeyT", VirtualKey('T'), {}, u't', u'T'},
    {0x070018, u"KeyU", VirtualKey('U'), {}, u'u', u'U'},
    {0x070019, u"KeyV", VirtualKey('V'), {}, u'v', u'V'},
    {0x07001A, u"KeyW", VirtualKey('W'), {}, u'w', u'W'},
    {0x07001B, u"KeyX", VirtualKey('X'), {}, u'x', u'X'},
    {0x07001C, u"KeyY", VirtualKey('Y'), {}, u'y', u'Y'},
    {0x07001D, u"KeyZ", VKEY_Z, {}, u'z', u'Z'},
    {0x07001E, u"Digit1", VirtualKey('1'), {}, u'1', u'!'},
    {0x07001F, u"Digit2", VKEY_2, {}, u'2', u'@'},
    {0x070020, u"Digit3", VirtualKey('3'), {}, u'3', u'#'},
    {0x070021, u"Digit4", VirtualKey('4'), {}, u'4', u'$'},
    {0x070022, u"Digit5", VirtualKey('5'), {}, u'5', u'%'},
    {0x070023, u"Digit6", VKEY_6, {}, u'6', u'^'},
    {0x070024, u"Digit7", VirtualKey('7'), {}, u'7', u'&'},
    {0x070025, u"Digit8", VirtualKey('8'), {}, u'8', u'*'},
    {0x070026, u"Digit9", VKEY_9, {}, u'9', u'('},
    {0x070027, u"Digit0", VKEY_0, {}, u'0', u')'},
    {0x070028, u"Enter", VKEY_RETURN, u"Enter", 0x0D, 0x0D},
    {0x070029, u"Escape", VKEY_ESCAPE, u"Escape", 0x1B, 0x1B},
    {0x07002A, u"Backspace", VKEY_BACK, u"Backspace", 0x08, 0x08},
    {0x07002B, u"Tab", VKEY_TAB, u"Tab", 0x09, 0x09},
    {0x07002C, u"Space", VKEY_SPACE, {}, u' ', u' '},
    {0x07002D, u"Minus", VKEY_OEM_MINUS, {}, u'-', u'_'},
    {0x07002E, u"Equal", VKEY_OEM_PLUS, {}, u'=', u'+'},
    {0x07002F, u"BracketLeft", VKEY_OEM_4, {}, u'[', u'{'},
    {0x070030, u"BracketRight", VKEY_OEM_6, {}, u']', u'}'},
    {0x070031, u"Backslash", VKEY_OEM_5, {}, u'\\', u'|'},
    {0x070033, u"Semicolon", VKEY_OEM_1, {}, u';', u':'},
    {0x070034, u"Quote", VKEY_OEM_7, {}, u'\'', u'"'},
    {0x070035, u"Backquote", VKEY_OEM_3, {}, u'`', u'~'},
    {0x070036, u"Comma", VKEY_OEM_COMMA, {}, u',', u'<'},
    {0x070037, u"Period", VKEY_OEM_PERIOD, {}, u'.', u'>'},
    {0x070038, u"Slash", VKEY_OEM_2, {}, u'/', u'?'},
    {0x070039, u"CapsLock", VKEY_CAPITAL, u"CapsLock", 0, 0},
    {0x07003A, u"F1", VKEY_F1, u"F1", 0, 0},
    {0x07003B, u"F2", FunctionKey(2), u"F2", 0, 0},
    {0x07003C, u"F3", FunctionKey(3), u"F3", 0, 0},
    {0x07003D, u"F4", FunctionKey(4), u"F4", 0, 0},
    {0x07003E, u"F5", FunctionKey(5), u"F5", 0, 0},
    {0x07003F, u"F6", FunctionKey(6), u"F6", 0, 0},
    {0x070040, u"F7", FunctionKey(7), u"F7", 0, 0},
    {0x070041, u"F8", FunctionKey(8), u"F8", 0, 0},
    {0x070042, u"F9", FunctionKey(9), u"F9", 0, 0},
    {0x070043, u"F10", VKEY_F10, u"F10", 0, 0},
    {0x070044, u"F11", FunctionKey(11), u"F11", 0, 0},
    {0x070045, u"F12", FunctionKey(12), u"F12", 0, 0},
    {0x070046, u"PrintScreen", VKEY_SNAPSHOT, u"PrintScreen", 0, 0},
    {0x070047, u"ScrollLock", VKEY_SCROLL, u"ScrollLock", 0, 0},
    {0x070048, u"Pause", VKEY_PAUSE, u"Pause", 0, 0},
    {0x070049, u"Insert", VKEY_INSERT, u"Insert", 0, 0},
    {0x07004A, u"Home", VKEY_HOME, u"Home", 0, 0},
    {0x07004B, u"PageUp", VKEY_PRIOR, u"PageUp", 0, 0},
    {0x07004C, u"Delete", VKEY_DELETE, u"Delete", 0, 0},
    {0x07004D, u"End", VKEY_END, u"End", 0, 0},
    {0x07004E, u"PageDown", VKEY_NEXT, u"PageDown", 0, 0},
    {0x07004F, u"ArrowRight", VKEY_RIGHT, u"ArrowRight", 0, 0},
    {0x070050, u"ArrowLeft", VKEY_LEFT, u"ArrowLeft", 0, 0},
    {0x070051, u"ArrowDown", VKEY_DOWN, u"ArrowDown", 0, 0},
    {0x070052, u"ArrowUp", VKEY_UP, u"ArrowUp", 0, 0},
    {0x070053, u"NumLock", VKEY_NUMLOCK, u"NumLock", 0, 0},
    {0x070054,
     u"NumpadDivide",
     VKEY_DIVIDE,
     {},
     u'/',
     u'/',
     KeyLocation::kNumpad},
    {0x070055,
     u"NumpadMultiply",
     VKEY_MULTIPLY,
     {},
     u'*',
     u'*',
     KeyLocation::kNumpad},
    {0x070056,
     u"NumpadSubtract",
     VKEY_SUBTRACT,
     {},
     u'-',
     u'-',
     KeyLocation::kNumpad},
    {0x070057, u"NumpadAdd", VKEY_ADD, {}, u'+', u'+', KeyLocation::kNumpad},
    {0x070058, u"NumpadEnter", VKEY_RETURN, u"Enter", 0x0D, 0x0D,
     KeyLocation::kNumpad},
    {0x070059,
     u"Numpad1",
     NumpadKey(1),
     {},
     u'1',
     u'1',
     KeyLocation::kNumpad,
     VKEY_END,
     u"End"},
    {0x07005A,
     u"Numpad2",
     NumpadKey(2),
     {},
     u'2',
     u'2',
     KeyLocation::kNumpad,
     VKEY_DOWN,
     u"ArrowDown"},
    {0x07005B,
     u"Numpad3",
     NumpadKey(3),
     {},
     u'3',
     u'3',
     KeyLocation::kNumpad,
     VKEY_NEXT,
     u"PageDown"},
    {0x07005C,
     u"Numpad4",
     NumpadKey(4),
     {},
     u'4',
     u'4',
     KeyLocation::kNumpad,
     VKEY_LEFT,
     u"ArrowLeft"},
    {0x07005D,
     u"Numpad5",
     NumpadKey(5),
     {},
     u'5',
     u'5',
     KeyLocation::kNumpad,
     VKEY_CLEAR,
     u"Clear"},
    {0x07005E,
     u"Numpad6",
     NumpadKey(6),
     {},
     u'6',
     u'6',
     KeyLocation::kNumpad,
     VKEY_RIGHT,
     u"ArrowRight"},
    {0x07005F,
     u"Numpad7",
     NumpadKey(7),
     {},
     u'7',
     u'7',
     KeyLocation::kNumpad,
     VKEY_HOME,
     u"Home"},
    {0x070060,
     u"Numpad8",
     NumpadKey(8),
     {},
     u'8',
     u'8',
     KeyLocation::kNumpad,
     VKEY_UP,
     u"ArrowUp"},
    {0x070061,
     u"Numpad9",
     VKEY_NUMPAD9,
     {},
     u'9',
     u'9',
     KeyLocation::kNumpad,
     VKEY_PRIOR,
     u"PageUp"},
    {0x070062,
     u"Numpad0",
     VKEY_NUMPAD0,
     {},
     u'0',
     u'0',
     KeyLocation::kNumpad,
     VKEY_INSERT,
     u"Insert"},
    {0x070063,
     u"NumpadDecimal",
     VKEY_DECIMAL,
     {},
     u'.',
     u'.',
     KeyLocation::kNumpad,
     VKEY_DELETE,
     u"Delete"},
    {0x070064, u"IntlBackslash", VKEY_OEM_102, {}, u'\\', u'|'},
    {0x070065, u"ContextMenu", VKEY_APPS, u"ContextMenu", 0, 0},
    {0x070067,
     u"NumpadEqual",
     VKEY_UNKNOWN,
     {},
     u'=',
     u'=',
     KeyLocation::kNumpad},
    {0x070068, u"F13", FunctionKey(13), u"F13", 0, 0},
    {0x070069, u"F14", FunctionKey(14), u"F14", 0, 0},
    {0x07006A, u"F15", FunctionKey(15), u"F15", 0, 0},
    {0x07006B, u"F16", FunctionKey(16), u"F16", 0, 0},
    {0x07006C, u"F17", FunctionKey(17), u"F17", 0, 0},
    {0x07006D, u"F18", FunctionKey(18), u"F18", 0, 0},
    {0x07006E, u"F19", FunctionKey(19), u"F19", 0, 0},
    {0x07006F, u"F20", FunctionKey(20), u"F20", 0, 0},
    {0x070070, u"F21", FunctionKey(21), u"F21", 0, 0},
    {0x070071, u"F22", FunctionKey(22), u"F22", 0, 0},
    {0x070072, u"F23", FunctionKey(23), u"F23", 0, 0},
    {0x070073, u"F24", VKEY_F24, u"F24", 0, 0},
    {0x070075, u"Help", VKEY_HELP, u"Help", 0, 0},
    {0x070085,
     u"NumpadComma",
     VKEY_OEM_COMMA,
     {},
     u',',
     u',',
     KeyLocation::kNumpad},
    {0x0700E0, u"ControlLeft", VKEY_CONTROL, u"Control", 0, 0,
     KeyLocation::kLeft},
    {0x0700E1, u"ShiftLeft", VKEY_SHIFT, u"Shift", 0, 0, KeyLocation::kLeft},
    {0x0700E2, u"AltLeft", VKEY_MENU, u"Alt", 0, 0, KeyLocation::kLeft},
    {0x0700E3, u"MetaLeft", VKEY_LWIN, u"Meta", 0, 0, KeyLocation::kLeft},
    {0x0700E4, u"ControlRight", VKEY_CONTROL, u"Control", 0, 0,
     KeyLocation::kRight},
    {0x0700E5, u"ShiftRight", VKEY_SHIFT, u"Shift", 0, 0, KeyLocation::kRight},
    {0x0700E6, u"AltRight", VKEY_MENU, u"Alt", 0, 0, KeyLocation::kRight},
    {0x0700E7, u"MetaRight", VKEY_RWIN, u"Meta", 0, 0, KeyLocation::kRight},
};

bool IsLetter(const UsKey& key) {
  return key.key_code >= VKEY_A && key.key_code <= VKEY_Z;
}

}  // namespace

const UsKey* FindUsKey(uint32_t usage) {
  const UsKey* const found =
      std::ranges::lower_bound(kKeys, usage, {}, &UsKey::usage);
  return found != std::end(kKeys) && found->usage == usage ? found : nullptr;
}

bool IsNavigationKey(const UsKey& key, const KeyState& state) {
  return key.navigation_key_code != VKEY_UNKNOWN &&
         (!state.num_lock || state.shift);
}

std::u16string UsKeyName(const UsKey& key, const KeyState& state) {
  if (IsNavigationKey(key, state)) {
    return std::u16string(key.navigation_name);
  }
  if (!key.name.empty()) {
    return std::u16string(key.name);
  }
  // PlatformKeyMap::DomKeyFromKeyboardCodeImpl(): what the key types without
  // Control and Alt. Caps Lock turns Shift around for letters alone.
  const bool shifted = state.shift != (state.caps_lock && IsLetter(key));
  return std::u16string(1, shifted ? key.shifted_character : key.character);
}

std::optional<char16_t> UsKeyCharacter(const UsKey& key,
                                       const KeyState& state) {
  if (!key.character || IsNavigationKey(key, state)) {
    return std::nullopt;
  }
  if (!state.control) {
    const bool shifted = state.shift != (state.caps_lock && IsLetter(key));
    return shifted ? key.shifted_character : key.character;
  }
  // The US layout has nothing for Control and Alt together, and for Control
  // only what follows, a few of them with Shift alone.
  if (state.alt) {
    return std::nullopt;
  }
  if (IsLetter(key)) {
    return static_cast<char16_t>(key.key_code - VKEY_A + 1);
  }
  if (key.location == KeyLocation::kNumpad && key.key_code != VKEY_RETURN) {
    return std::nullopt;
  }
  if (state.shift) {
    switch (key.key_code) {
      case VKEY_2:
        return u'\0';
      case VKEY_6:
        return u'\x1E';
      case VKEY_OEM_MINUS:
        return u'\x1F';
      default:
        return std::nullopt;
    }
  }
  switch (key.key_code) {
    case VKEY_BACK:
      return u'\x7F';
    case VKEY_RETURN:
      return u'\n';
    case VKEY_ESCAPE:
    case VKEY_OEM_4:
      return u'\x1B';
    case VKEY_SPACE:
      return u' ';
    case VKEY_OEM_5:
    case VKEY_OEM_102:
      return u'\x1C';
    case VKEY_OEM_6:
      return u'\x1D';
    default:
      return std::nullopt;
  }
}

std::u16string CharacterKeyName(char32_t character) {
  // KeycodeConverter::DomKeyToKeyString(): the characters that dom_key_data.inc
  // names.
  switch (character) {
    case U'\b':
      return u"Backspace";
    case U'\t':
      return u"Tab";
    case U'\r':
      return u"Enter";
    case U'\x1B':
      return u"Escape";
    case U'\x7F':
      return u"Delete";
    default: {
      std::u16string name;
      base::WriteUnicodeCharacter(static_cast<int32_t>(character), &name);
      return name;
    }
  }
}

bool IsModifierKeyName(std::u16string_view name) {
  static constexpr std::u16string_view kModifiers[] = {
      u"Accel",   u"Alt",     u"AltGraph",   u"CapsLock",
      u"Control", u"Fn",      u"FnLock",     u"Hyper",
      u"Meta",    u"NumLock", u"Shift",      u"ScrollLock",
      u"Super",   u"Symbol",  u"SymbolLock", u"ShiftLevel5"};
  return std::ranges::contains(kModifiers, name);
}

}  // namespace mitto
