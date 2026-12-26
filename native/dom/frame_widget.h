// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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
