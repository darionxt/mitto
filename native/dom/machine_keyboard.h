// Copyright 2018 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The keyboard of a Page's Machine: which keys are down and which locks are on,
// and what Chrome's browser process on Windows sends the renderer as a key goes
// down or comes up. The browser reads the modifiers of each message as Windows
// has them by then, so the one of a Shift key going down says Shift already.
//
// Upstream: ui/events/win/events_win_utils.cc
// Upstream: ui/events/blink/web_input_event.cc
// Upstream: components/input/native_web_keyboard_event_aura.cc
// Upstream: ui/base/ime/win/input_method_win_base.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_aura.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_event_handler.cc
// Upstream: ui/events/event.cc

#ifndef MITTO_DOM_MACHINE_KEYBOARD_H_
#define MITTO_DOM_MACHINE_KEYBOARD_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/flat_set.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/web_keyboard_event.h"

namespace mitto {

// One key that goes down or comes up.
struct KeyStroke {
  // The key as FindUsKey() takes it, or 0 for a character that no US key types,
  // which has no code.
  uint32_t usage = 0;
  bool down = true;
  // Whether the event says Shift with no Shift key down, and whether it is no
  // repeat although the key is down.
  bool says_shift = false;
  bool never_repeats = false;
  // The character that the key is and types whatever is down beside it, or 0
  // for the key's own.
  char32_t character = 0;
};

class MachineKeyboard {
 public:
  MachineKeyboard();
  MachineKeyboard(const MachineKeyboard&) = delete;
  MachineKeyboard& operator=(const MachineKeyboard&) = delete;
  ~MachineKeyboard();

  // The events of `stroke`, the oldest first: that of the key and, where
  // Windows posts one, that of its character. None for the Enter key's release
  // when its press did not reach the page.
  std::vector<WebKeyboardEvent> Play(const KeyStroke& stroke);

  // The bits of WebInputEvent::Modifiers of the keys that are down and of the
  // locks, which the events of the mouse have too.
  uint32_t Modifiers() const;

 private:
  bool IsDown(uint32_t usage) const { return down_.contains(usage); }
  KeyState State() const;

  // The usages of the keys that are down, and the locks.
  base::flat_set<uint32_t> down_;
  bool caps_lock_ = false;
  bool num_lock_ = false;
  bool scroll_lock_ = false;
  // RenderWidgetHostViewAura's accept_return_character_: whether the Enter key
  // is down, without which the character of Control and M goes nowhere.
  bool accept_return_character_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_MACHINE_KEYBOARD_H_
