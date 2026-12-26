// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Apple Computer, Inc.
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
// What a KeyboardEvent and a MouseEvent share, as Blink's UIEventWithKeyState
// has it, which is no interface of its own: the modifier keys, locks and
// buttons that are down, as the bits of WebInputEvent::Modifiers.
//
// Upstream: third_party/blink/renderer/core/events/ui_event_with_key_state.h
// Upstream: third_party/blink/renderer/core/events/ui_event_with_key_state.cc

#ifndef MITTO_DOM_UI_EVENT_WITH_KEY_STATE_H_
#define MITTO_DOM_UI_EVENT_WITH_KEY_STATE_H_

#include <stdint.h>

#include <string>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/ui_event.h"
#include "mitto/dom/web_input_event.h"

namespace mitto {

class UIEventWithKeyState : public UIEvent {
 public:
  ~UIEventWithKeyState() override;

  // The members that both interfaces have.
  bool CtrlKey() const { return modifiers_ & WebInputEvent::kControlKey; }
  bool ShiftKey() const { return modifiers_ & WebInputEvent::kShiftKey; }
  bool AltKey() const { return modifiers_ & WebInputEvent::kAltKey; }
  bool MetaKey() const { return modifiers_ & WebInputEvent::kMetaKey; }
  bool GetModifierState(const std::u16string& key_identifier) const;

  // The bits of WebInputEvent::Modifiers.
  uint32_t GetModifiers() const { return modifiers_; }

  // Sets the keys and locks of `modifiers` in `init`.
  static void SetFromWebInputEventModifiers(bindings::EventModifierInit& init,
                                            uint32_t modifiers);

 protected:
  UIEventWithKeyState(const std::u16string& type,
                      const bindings::EventModifierInit& init);
  // For an event of the user's input at `platform_time_stamp`, whose modifiers
  // are those of the message that it came as.
  UIEventWithKeyState(const std::u16string& type,
                      const bindings::UIEventInit& init,
                      uint32_t modifiers,
                      base::TimeTicks platform_time_stamp);

  void InitModifiers(bool ctrl_key,
                     bool alt_key,
                     bool shift_key,
                     bool meta_key);

  uint32_t modifiers_ = WebInputEvent::kNoModifiers;
};

// `event` or the nearest event that it stands for, as its underlying event,
// that has the state of the modifier keys: a KeyboardEvent or a MouseEvent,
// or null.
const UIEventWithKeyState* FindEventWithKeyState(const Event* event);

}  // namespace mitto

#endif  // MITTO_DOM_UI_EVENT_WITH_KEY_STATE_H_
