// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a frame does with a key that comes to it: the keydown, keypress or keyup
// at the element with the focus, and the user activation that a key gives.
//
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.h
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.cc
// Upstream: third_party/blink/renderer/core/input/event_handling_util.cc

#ifndef MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_
#define MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_

#include "mitto/dom/web_input_event.h"

namespace mitto {

class Frame;
class KeyboardEvent;
struct WebKeyboardEvent;

class KeyboardEventManager {
 public:
  // `frame`'s document gets `key`. A listener may take the frame away, which
  // lives until the task ends.
  static WebInputEventResult KeyEvent(Frame& frame,
                                      const WebKeyboardEvent& key);
  // Gives the focus to the element of `frame`'s document whose access key
  // `event`, a character with Alt, is, and does what that element's access key
  // does. Returns whether there is one.
  static bool HandleAccessKey(Frame& frame, const WebKeyboardEvent& event);
  // What `event`, which no listener canceled and no element handled, does in
  // `frame`'s document, whose it is: the editor's commands, Tab, which moves
  // the focus, as the arrow keys, Home and End do in a focusgroup, and Escape,
  // which is a close request.
  static void DefaultKeyboardEventHandler(Frame& frame, KeyboardEvent& event);
};

}  // namespace mitto

#endif  // MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_
