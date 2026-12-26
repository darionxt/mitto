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
//
// The widget of a window, which gets what the user types there and hands it to
// the frame with the focus, as Blink's WebFrameWidgetImpl does with what the
// browser process sends it. The top-level frame holds it.
//
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.h
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.cc

#ifndef MITTO_DOM_FRAME_WIDGET_H_
#define MITTO_DOM_FRAME_WIDGET_H_

#include "base/memory/raw_ref.h"
#include "mitto/dom/web_input_event.h"

namespace mitto {

class Frame;
struct WebKeyboardEvent;

class FrameWidget {
 public:
  // The widget of the window whose top-level frame is `top`, which holds it.
  explicit FrameWidget(Frame& top);
  FrameWidget(const FrameWidget&) = delete;
  FrameWidget& operator=(const FrameWidget&) = delete;
  ~FrameWidget();

  // HandleKeyEvent() and HandleCharEvent().
  WebInputEventResult HandleKeyboardEvent(const WebKeyboardEvent& event);

 private:
  WebInputEventResult HandleKeyEvent(const WebKeyboardEvent& event);
  WebInputEventResult HandleCharEvent(const WebKeyboardEvent& event);

  const raw_ref<Frame> top_;
  // keyPress events to be suppressed if the associated keyDown event was
  // handled.
  bool suppress_next_keypress_event_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_WIDGET_H_
