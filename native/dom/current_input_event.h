// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The mouse or keyboard event that the main thread handles, which tells what a
// person's own input asks for from what a script's event does, as Blink's
// CurrentInputEvent has it.
//
// Upstream: third_party/blink/renderer/core/events/current_input_event.h
// Upstream: third_party/blink/renderer/core/events/current_input_event.cc

#ifndef MITTO_DOM_CURRENT_INPUT_EVENT_H_
#define MITTO_DOM_CURRENT_INPUT_EVENT_H_

#include "base/auto_reset.h"

namespace mitto {

struct WebKeyboardEvent;
struct WebMouseEvent;

class CurrentInputEvent {
 public:
  // The event that is handled, null for none and for one of the other kind.
  static const WebMouseEvent* GetMouseEvent();
  static const WebKeyboardEvent* GetKeyboardEvent();

  // Makes `event` the current one while this lives, on the stack only.
  class Scope {
   public:
    explicit Scope(const WebMouseEvent& event);
    explicit Scope(const WebKeyboardEvent& event);
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope();

   private:
    const base::AutoReset<const WebMouseEvent*> mouse_event_;
    const base::AutoReset<const WebKeyboardEvent*> keyboard_event_;
  };

  CurrentInputEvent() = delete;
};

}  // namespace mitto

#endif  // MITTO_DOM_CURRENT_INPUT_EVENT_H_
