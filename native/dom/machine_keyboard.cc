// Copyright 2018 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/machine_keyboard.h"

#include <string>
#include <utility>

#include "base/strings/utf_string_conversion_utils.h"

namespace mitto {
namespace {

// The usages of the keys that modify others, the left one and the right one.
constexpr uint32_t kControlKeys[] = {0x0700E0, 0x0700E4};
constexpr uint32_t kShiftKeys[] = {0x0700E1, 0x0700E5};
constexpr uint32_t kAltKeys[] = {0x0700E2, 0x0700E6};
constexpr uint32_t kMetaKeys[] = {0x0700E3, 0x0700E7};

// DomCodeToWebInputEventModifiers()
uint32_t LocationModifiers(KeyLocation location) {
  switch (location) {
    case KeyLocation::kStandard:
      return WebInputEvent::kNoModifiers;
    case KeyLocation::kLeft:
      return WebInputEvent::kIsLeft;
    case KeyLocation::kRight:
      return WebInputEvent::kIsRight;
    case KeyLocation::kNumpad:
      return WebInputEvent::kIsKeyPad;
  }
}

std::u16string ToText(char32_t character) {
  std::u16string text;
  base::WriteUnicodeCharacter(static_cast<int32_t>(character), &text);
  return text;
}

}  // namespace

MachineKeyboard::MachineKeyboard() = default;
MachineKeyboard::~MachineKeyboard() = default;

std::vector<WebKeyboardEvent> MachineKeyboard::Play(const KeyStroke& stroke) {
  const UsKey* const key = FindUsKey(stroke.usage);
  const bool was_down = key && IsDown(stroke.usage);
  if (key) {
    if (!stroke.down) {
      down_.erase(stroke.usage);
    } else if (down_.insert(stroke.usage).second) {
      // A lock turns as its key goes down, and not as Windows repeats it.
      switch (key->key_code) {
        case VKEY_CAPITAL:
          caps_lock_ = !caps_lock_;
          break;
        case VKEY_NUMLOCK:
          num_lock_ = !num_lock_;
          break;
        case VKEY_SCROLL:
          scroll_lock_ = !scroll_lock_;
          break;
        default:
          break;
      }
    }
  }

  KeyState state = State();
  state.shift |= stroke.says_shift;
  // A key that is a character is that whatever Num Lock says.
  const bool navigates =
      key && !stroke.character && IsNavigationKey(*key, state);

  // RenderWidgetHostViewEventHandler::OnKeyEvent()
  if (key && key->key_code == VKEY_RETURN) {
    if (!stroke.down && !accept_return_character_) {
      return {};
    }
    accept_return_character_ = stroke.down;
  }

  WebKeyboardEvent event;
  event.type = stroke.down ? WebKeyboardEvent::Type::kRawKeyDown
                           : WebKeyboardEvent::Type::kKeyUp;
  event.modifiers = Modifiers();
  if (stroke.says_shift) {
    event.modifiers |= WebInputEvent::kShiftKey;
  }
  // Windows lets Shift go for a key of the numeric pad that Shift made one of
  // navigation, as Num Lock is on.
  if (navigates && num_lock_) {
    event.modifiers &= ~WebInputEvent::kShiftKey;
  }
  event.time_stamp = base::TimeTicks::Now();
  // Windows sends F10 and any key that is down with Alt and without Control as
  // a message of the system.
  event.is_system_key =
      !state.control && (state.alt || (key && (key->key_code == VKEY_MENU ||
                                               key->key_code == VKEY_F10)));
  // KeyEventFromMSG() marks only a WM_KEYDOWN as a repeat.
  if (stroke.down && was_down && !stroke.never_repeats &&
      !event.is_system_key) {
    event.modifiers |= WebInputEvent::kIsAutoRepeat;
  }
  if (key) {
    event.modifiers |= LocationModifiers(key->location);
    event.windows_key_code =
        navigates ? key->navigation_key_code : key->key_code;
    event.code = key->code;
  }
  event.key = stroke.character ? CharacterKeyName(stroke.character)
                               : UsKeyName(*key, state);

  std::vector<WebKeyboardEvent> events;
  events.push_back(event);
  if (!stroke.down) {
    return events;
  }

  // TranslateMessage()'s WM_CHAR or WM_SYSCHAR, which Windows posts behind the
  // message of the key, and the browser sends on without waiting for the page.
  std::u16string text;
  if (const std::optional<char16_t> character =
          key ? UsKeyCharacter(*key, state) : std::nullopt) {
    text = *character;
  } else if (stroke.character) {
    text = ToText(stroke.character);
  } else {
    return events;
  }
  // RenderWidgetHostViewAura::InsertChar()
  if (text == u"\r" && !accept_return_character_) {
    return events;
  }
  event.type = WebKeyboardEvent::Type::kChar;
  event.modifiers &= ~WebInputEvent::kIsAutoRepeat;
  event.time_stamp = base::TimeTicks::Now();
  event.windows_key_code = text[0];
  if (!stroke.character) {
    event.key = CharacterKeyName(text[0]);
  }
  // KeyEvent::GetCharacter(), which Control and Space give no character.
  if (state.control && text[0] >= 0x20 && text[0] <= 0x7E) {
    text[0] &= 0x1F;
  }
  event.text = std::move(text);
  events.push_back(std::move(event));
  return events;
}

KeyState MachineKeyboard::State() const {
  const auto is_down = [this](const uint32_t (&usages)[2]) {
    return IsDown(usages[0]) || IsDown(usages[1]);
  };
  return {.shift = is_down(kShiftKeys),
          .control = is_down(kControlKeys),
          .alt = is_down(kAltKeys),
          .caps_lock = caps_lock_,
          .num_lock = num_lock_};
}

uint32_t MachineKeyboard::Modifiers() const {
  // GetModifiersFromKeyState(), and EventFlagsToWebEventModifiers()
  const KeyState state = State();
  uint32_t modifiers = WebInputEvent::kNoModifiers;
  if (state.shift) {
    modifiers |= WebInputEvent::kShiftKey;
  }
  if (state.control) {
    modifiers |= WebInputEvent::kControlKey;
  }
  if (state.alt) {
    modifiers |= WebInputEvent::kAltKey;
  }
  if (IsDown(kMetaKeys[0]) || IsDown(kMetaKeys[1])) {
    modifiers |= WebInputEvent::kMetaKey;
  }
  if (caps_lock_) {
    modifiers |= WebInputEvent::kCapsLockOn;
  }
  if (num_lock_) {
    modifiers |= WebInputEvent::kNumLockOn;
  }
  if (scroll_lock_) {
    modifiers |= WebInputEvent::kScrollLockOn;
  }
  return modifiers;
}

}  // namespace mitto
