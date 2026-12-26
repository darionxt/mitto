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
// Upstream: third_party/blink/common/input/web_mouse_event.cc
// Upstream: components/input/render_widget_host_input_event_router.cc

#ifndef MITTO_DOM_FRAME_WIDGET_H_
#define MITTO_DOM_FRAME_WIDGET_H_

#include <stddef.h>

#include <variant>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/wheel_scroller.h"
#include "ui/gfx/geometry/point_f.h"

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
    return HasQueuedForFrame() || wheel_scroller_.HasQueuedEvents();
  }
  // The places of the moves and the turns of the wheel that the page is to get
  // in its next frame.
  std::vector<gfx::PointF> QueuedPositions() const;

  // A frame of Chrome's compositor begins, right before the main thread's.
  void BeginCompositorFrame(base::TimeTicks frame_time) {
    wheel_scroller_.BeginFrame(frame_time);
  }
  // Whether anything here asks for a frame.
  bool NeedsFrame() const {
    return HasQueuedForFrame() || wheel_scroller_.NeedsFrame();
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
  bool HasQueuedRawUpdates() const {
    return queued_raw_update_count_ > 0 || !raw_updates_.empty();
  }
  void DispatchRawUpdates();

  // Runs `done` with true once no move and no turn of the wheel waits, or with
  // false as the window goes.
  void CallWhenInputDispatched(base::OnceCallback<void(bool dispatched)> done);

  // InputHandlerProxy::PerformEventAttribution(): the innermost frame, of any
  // process, that an event of the mouse at `position` is for. Where frames are
  // in the window's documents, this lays them out.
  Frame& FrameAt(const gfx::PointF& position) const;

 private:
  // An event on its way from the browser process.
  struct RoutedEvent {
    RoutedEvent(base::WeakPtr<Frame> local_root,
                std::variant<WebMouseEvent, WebMouseWheelEvent> event);
    RoutedEvent(const RoutedEvent&);
    RoutedEvent(RoutedEvent&&);
    RoutedEvent& operator=(const RoutedEvent&);
    RoutedEvent& operator=(RoutedEvent&&);
    ~RoutedEvent();

    // The topmost frame of the process that gets it.
    base::WeakPtr<Frame> local_root;
    std::variant<WebMouseEvent, WebMouseWheelEvent> event;
  };

  WebInputEventResult HandleKeyEvent(const WebKeyboardEvent& event);
  WebInputEventResult HandleCharEvent(const WebKeyboardEvent& event);

  // Asks for a frame, and sends out what waits for it without one after 5
  // seconds: a document whose rendering waits, as for a style sheet, begins no
  // frame.
  void SetNeedsMainFrame();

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
  void ReleaseMouseCaptureBefore(const WebMouseEvent& event,
                                 Frame& target,
                                 std::vector<RoutedEvent>& events);
  // RenderWidgetHostInputEventRouter::DispatchMouseEvent(): appends to `events`
  // what each frame gets, the target the last.
  void RouteMouseEvent(const WebMouseEvent& event,
                       std::vector<RoutedEvent>& events);
  // SendMouseEnterOrLeaveEvents(): of those, what the frames get that the mouse
  // goes out of or into, and between, on its way to `target`, the topmost frame
  // of its process, and that one too if `include_target`.
  void SendMouseEnterOrLeaveEvents(const WebMouseEvent& event,
                                   Frame& target,
                                   WebInputEvent::Modifiers extra_modifiers,
                                   bool include_target,
                                   std::vector<RoutedEvent>& events);
  // Routes the moves that have come since the last time into routed_events_,
  // and those that also give a raw update into raw_updates_.
  void RouteQueuedMoves();
  // Those of `events` that are moves. Raw updates of them join whatever came
  // between, which moves don't.
  static std::vector<RoutedEvent> MovesIn(base::span<const RoutedEvent> events);
  // Hands `events` out. Each process has a queue of its own, where one event
  // stands for the moves that follow each other, with the place and the time of
  // the last, and one for the turns of the wheel, whatever the others got or
  // came of the other kind between them, as MainThreadEventQueueTask's
  // CoalesceWith() has it.
  void DispatchRoutedEvents(const std::vector<RoutedEvent>& events,
                            bool is_raw_update);
  // Of those, the one at `first` with the later ones that join it, which
  // `has_joined` then says of them.
  void DispatchMovesFrom(const std::vector<RoutedEvent>& events,
                         size_t first,
                         std::vector<bool>& has_joined,
                         bool is_raw_update);
  void DispatchWheelsFrom(const std::vector<RoutedEvent>& events,
                          size_t first,
                          std::vector<bool>& has_joined);
  // What wheel_scroller_ sends.
  void QueueWheelEvent(const WebMouseWheelEvent& event,
                       base::WeakPtr<Frame> target);
  bool HasQueuedForFrame() const {
    return !queued_moves_.empty() || !routed_events_.empty();
  }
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
  // How many of queued_moves_, its last ones, also give a raw update.
  size_t queued_raw_update_count_ = 0;
  // The moves that a raw update went out for, or is about to, with what the
  // frames get that the mouse went out of or into on the way, and the turns of
  // the wheel.
  std::vector<RoutedEvent> routed_events_;
  // Those of the moves whose raw update is about to go out.
  std::vector<RoutedEvent> raw_updates_;
  // MainThreadEventQueue's raf_fallback_timer_.
  base::OneShotTimer raf_fallback_timer_;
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
