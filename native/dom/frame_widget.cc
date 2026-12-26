// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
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

#include "mitto/dom/frame_widget.h"

#include "base/check.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/keyboard_event_manager.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

FrameWidget::FrameWidget(Frame& top) : top_(top) {}

FrameWidget::~FrameWidget() = default;

WebInputEventResult FrameWidget::HandleKeyboardEvent(
    const WebKeyboardEvent& event) {
  // The default action of a key may run what takes its realm from the current
  // context, such as a navigation: that of the window which gets the event.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!ExecutionContext::V8ContextOf(
           isolate, top_->GetFocusController().FocusedOrMainFrame().DomWindow())
           .ToLocal(&context)) {
    return WebInputEventResult::kNotHandled;
  }
  const v8::Context::Scope context_scope(context);
  return event.type == WebKeyboardEvent::Type::kChar ? HandleCharEvent(event)
                                                     : HandleKeyEvent(event);
}

WebInputEventResult FrameWidget::HandleKeyEvent(const WebKeyboardEvent& event) {
  // Please refer to the comments explaining the suppress_next_keypress_event_
  // member. It is set if the keydown is handled. A keydown event is typically
  // associated with a keypress event and a keyup event. We reset this flag here
  // as this is a new keydown event.
  suppress_next_keypress_event_ = false;

  Frame& frame = top_->GetFocusController().FocusedOrMainFrame();
  const WebInputEventResult result =
      KeyboardEventManager::KeyEvent(frame, event);
  if (result != WebInputEventResult::kNotHandled &&
      event.type == WebKeyboardEvent::Type::kRawKeyDown) {
    // Suppress the next keypress event. Blink asks a plugin first, which a Page
    // has none of.
    suppress_next_keypress_event_ = true;
  }
  return result;
}

WebInputEventResult FrameWidget::HandleCharEvent(
    const WebKeyboardEvent& event) {
  DCHECK(event.type == WebKeyboardEvent::Type::kChar);

  // Please refer to the comments explaining the suppress_next_keypress_event_
  // member. We reset this flag here as it only applies to the current keypress
  // event.
  const bool suppress = suppress_next_keypress_event_;
  suppress_next_keypress_event_ = false;

  if (!event.IsCharacterKey()) {
    return WebInputEventResult::kHandledSuppressed;
  }

  Frame& frame = top_->GetFocusController().FocusedOrMainFrame();
  // Accesskeys are triggered by char events and can't be suppressed.
  // It is unclear whether a keypress should be dispatched as well
  // crbug.com/563507
  if (KeyboardEventManager::HandleAccessKey(frame, event)) {
    return WebInputEventResult::kHandledSystem;
  }

  // Safari 3.1 does not pass off windows system key messages (WM_SYSCHAR) to
  // the eventHandler::keyEvent. We mimic this behavior on all platforms since
  // for now we are converting other platform's key events to windows key
  // events.
  if (event.is_system_key) {
    return WebInputEventResult::kNotHandled;
  }

  if (suppress) {
    return WebInputEventResult::kHandledSuppressed;
  }

  return KeyboardEventManager::KeyEvent(frame, event);
}

}  // namespace mitto
