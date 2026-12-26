// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a frame does with a key that comes to it: the keydown, keypress or keyup
// at the element with the focus, and the user activation that a key gives.
//
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.h
// Upstream: third_party/blink/renderer/core/input/keyboard_event_manager.cc
// Upstream: third_party/blink/renderer/core/input/event_handling_util.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc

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
  // `frame`'s document, whose it is: the editor's commands, the text that the
  // key types, Tab, which moves the focus, as the arrow keys, Home and End do
  // in a focusgroup, and Escape, which is a close request.
  static void DefaultKeyboardEventHandler(Frame& frame, KeyboardEvent& event);
};

}  // namespace mitto

#endif  // MITTO_DOM_KEYBOARD_EVENT_MANAGER_H_
