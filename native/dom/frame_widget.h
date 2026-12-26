// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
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
// The widget of a window, which gets what the user does there: it hands a key
// to the frame with the focus, and the mouse to the one under it, as Blink's
// WebFrameWidgetImpl does with what the browser process sends it. The top-level
// frame holds it. Chrome has a widget and a queue for each frame that is in
// another process than its parent, and its browser process says which gets the
// mouse; here one widget does all of that.
//
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.h
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.cc
// Upstream: third_party/blink/renderer/platform/widget/input/main_thread_event_queue.cc
// Upstream: components/input/render_widget_host_input_event_router.cc

#ifndef MITTO_DOM_FRAME_WIDGET_H_
#define MITTO_DOM_FRAME_WIDGET_H_

#include <stddef.h>

#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/wheel_scroller.h"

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

  // MainThreadEventQueue::HandleEvent(): a move waits for the next frame of the
  // window, with those that came before it, and any other event goes out at
  // once behind them.
  void HandleMouseEvent(const WebMouseEvent& event);
  // The wheel has turned: the event waits for the next frame too, and scrolls
  // what is under the mouse unless a listener cancels it.
  void HandleWheelEvent(const WebMouseWheelEvent& event);
  // DispatchRafAlignedInput(): the moves and the turns of the wheel that wait,
  // as a frame begins.
  void DispatchRafAlignedInput();
  bool HasQueuedInput() const {
    return !queued_moves_.empty() || !queued_wheels_.empty() ||
           wheel_scroller_.HasQueuedEvents();
  }

  // A frame of Chrome's compositor begins, right before the main thread's.
  void BeginCompositorFrame(base::TimeTicks frame_time) {
    wheel_scroller_.BeginFrame(frame_time);
  }
  // Whether anything here asks for a frame.
  bool NeedsFrame() const {
    return !queued_moves_.empty() || !queued_wheels_.empty() ||
           wheel_scroller_.NeedsFrame();
  }

  // SetMouseCapture(): the topmost frame of a process, `local_root`, gets the
  // mouse while a button is down, wherever it is, if the last button went down
  // there, or no longer.
  void SetMouseCapture(Frame& local_root, bool capture);

  // BeginMainFrame() of each topmost frame of a process: tells what has come
  // under the mouse, which did not move, since the last layout or scroll.
  void RecomputeMouseHoverState();

  // SetHasPointerRawUpdateEventHandlers(): a node or a window has got a
  // listener for pointerrawupdate. From then on each move also gives such an
  // event, in every window. It waits for DispatchRawUpdates(), which the caller
  // of HandleMouseEvent() runs behind the input that has already come, or for
  // what sends the moves out.
  static void SetHasPointerRawUpdateEventHandlers();
  static bool HasPointerRawUpdateEventHandlers();
  bool HasQueuedRawUpdates() const { return !queued_raw_updates_.empty(); }
  void DispatchRawUpdates();

  // Runs `done` with true once no move and no turn of the wheel waits, or with
  // false as the window goes.
  void CallWhenInputDispatched(base::OnceCallback<void(bool dispatched)> done);

  // The frame that has the mouse, by the last move, or null.
  Frame* FrameUnderMouse() const;

 private:
  struct QueuedWheel {
    QueuedWheel(const WebMouseWheelEvent& event,
                base::WeakPtr<Frame> target,
                size_t moves_before);
    QueuedWheel(const QueuedWheel&);
    QueuedWheel(QueuedWheel&&);
    QueuedWheel& operator=(const QueuedWheel&);
    QueuedWheel& operator=(QueuedWheel&&);
    ~QueuedWheel();

    WebMouseWheelEvent event;
    // The topmost frame of the process that gets it.
    base::WeakPtr<Frame> target;
    // How many of queued_moves_ came before it.
    size_t moves_before;
  };

  WebInputEventResult HandleKeyEvent(const WebKeyboardEvent& event);
  WebInputEventResult HandleCharEvent(const WebKeyboardEvent& event);

  // MouseContextMenu(): the contextmenu event of the button that came up in the
  // process of `local_root`, for the frame of it under the mouse.
  void MouseContextMenu(Frame& local_root, const WebMouseEvent& event);

  // RenderWidgetHostInputEventRouter::FindMouseEventTarget(): the topmost frame
  // of the process that gets the event: the one that has the mouse captured, or
  // the one whose document is at the place.
  Frame& FindMouseEventTarget(const WebMouseEvent& event);
  // What DispatchMouseEvent() of the router does first with an event for
  // `target`: the mouse is no longer captured once a button comes up, or none
  // is down.
  void ReleaseMouseCaptureBefore(const WebMouseEvent& event, Frame& target);
  // RenderWidgetHostInputEventRouter::SendMouseEnterOrLeaveEvents(): tells the
  // frames that the mouse goes out of or into, and between, on its way to
  // `target`, the topmost frame of its process, and that one too if
  // `include_target`.
  void SendMouseEnterOrLeaveEvents(
      const WebMouseEvent& event,
      Frame& target,
      WebInputEvent::Modifiers extra_modifiers = WebInputEvent::kNoModifiers,
      bool include_target = false);
  // MainThreadEventQueueTask's CoalesceWith(): hands the move at `begin` out as
  // one event with those behind it to the same frame, with the place and the
  // time of the last. Returns the index of the first that is not among them.
  size_t DispatchMovesFrom(const std::vector<WebMouseEvent>& moves,
                           size_t begin,
                           bool is_raw_update);
  // The same for the turns of the wheel.
  size_t DispatchWheelsFrom(const std::vector<QueuedWheel>& wheels,
                            size_t begin);
  void QueueWheelEvent(const WebMouseWheelEvent& event,
                       base::WeakPtr<Frame> target);
  // The event in the document of `local_root`, and of those in it.
  void DispatchMouseEvent(Frame& local_root,
                          const WebMouseEvent& event,
                          const std::vector<WebMouseEvent>& coalesced_events,
                          bool is_raw_update = false);

  const raw_ref<Frame> top_;
  // keyPress events to be suppressed if the associated keyDown event was
  // handled.
  bool suppress_next_keypress_event_ = false;
  std::vector<WebMouseEvent> queued_moves_;
  std::vector<QueuedWheel> queued_wheels_;
  std::vector<WebMouseEvent> queued_raw_updates_;
  std::vector<base::OnceCallback<void(bool dispatched)>> when_dispatched_;
  // The topmost frame of the process that the last event of the mouse went to.
  base::WeakPtr<Frame> last_mouse_move_target_;
  // The one that the last button that is down went down in, and the one that
  // gets the mouse until all are up.
  base::WeakPtr<Frame> last_mouse_down_target_;
  base::WeakPtr<Frame> mouse_capture_target_;
  WheelScroller wheel_scroller_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_WIDGET_H_
