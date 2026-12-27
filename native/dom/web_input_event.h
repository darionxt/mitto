// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a person's input says beside its key or its place, as Blink's
// WebInputEvent and WebPointerProperties name it: the modifier keys, locks and
// buttons that are down, which UIEventWithKeyState keeps as bits.
//
// Upstream: third_party/blink/public/common/input/web_input_event.h
// Upstream: third_party/blink/public/common/input/web_pointer_properties.h
// Upstream: third_party/blink/public/platform/web_input_event_result.h

#ifndef MITTO_DOM_WEB_INPUT_EVENT_H_
#define MITTO_DOM_WEB_INPUT_EVENT_H_

#include <stdint.h>

namespace mitto {

// Blink's WebInputEventResult.
enum class WebInputEventResult {
  // Event was not consumed by application or system.
  kNotHandled,
  // Event was consumed but suppressed before dispatched to application.
  kHandledSuppressed,
  // Event was consumed by application itself; ie. a script handler calling
  // preventDefault.
  kHandledApplication,
  // Event was consumed by the system; ie. executing the default action.
  kHandledSystem,
};

class WebInputEvent {
 public:
  WebInputEvent() = delete;

  enum Modifiers : uint32_t {
    kNoModifiers = 0,

    // modifiers for all events:
    kShiftKey = 1 << 0,
    kControlKey = 1 << 1,
    kAltKey = 1 << 2,
    kMetaKey = 1 << 3,

    // modifiers for keyboard events:
    kIsKeyPad = 1 << 4,
    kIsAutoRepeat = 1 << 5,

    // modifiers for mouse events:
    kLeftButtonDown = 1 << 6,
    kMiddleButtonDown = 1 << 7,
    kRightButtonDown = 1 << 8,

    // Toggle modifers for all events.
    kCapsLockOn = 1 << 9,
    kNumLockOn = 1 << 10,

    kIsLeft = 1 << 11,
    kIsRight = 1 << 12,

    kAltGrKey = 1 << 15,
    kFnKey = 1 << 16,
    kSymbolKey = 1 << 17,

    kScrollLockOn = 1 << 18,

    kBackButtonDown = 1 << 20,
    kForwardButtonDown = 1 << 21,

    // Represents movement as a result of content changing under the cursor,
    // not actual physical movement of the pointer
    kRelativeMotionEvent = 1 << 22,

    // The set of non-stateful modifiers that specifically change the
    // interpretation of the key being pressed. For example; IsLeft,
    // IsRight, IsComposing don't change the meaning of the key
    // being pressed. NumLockOn, ScrollLockOn, CapsLockOn are stateful
    // and don't indicate explicit depressed state.
    kKeyModifiers = kSymbolKey | kFnKey | kAltGrKey | kMetaKey | kAltKey |
                    kControlKey | kShiftKey,

    kInputModifiers = kShiftKey | kControlKey | kAltKey | kMetaKey,
  };
};

class WebPointerProperties {
 public:
  WebPointerProperties() = delete;

  // MouseEvent's button.
  enum class Button : int16_t {
    kNoButton = -1,
    kLeft = 0,
    kMiddle = 1,
    kRight = 2,
    kBack = 3,
    kForward = 4,
  };

  // The bits of MouseEvent's buttons.
  enum class Buttons : uint16_t {
    kNoButton = 0,
    kLeft = 1 << 0,
    kRight = 1 << 1,
    kMiddle = 1 << 2,
    kBack = 1 << 3,
    kForward = 1 << 4,
  };
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_INPUT_EVENT_H_
