// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/exported/web_view_impl.cc
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.h
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.cc
// Upstream: third_party/blink/renderer/core/input/widget_event_handler.cc
// Upstream: third_party/blink/renderer/platform/widget/input/main_thread_event_queue.cc
// Upstream: third_party/blink/common/input/web_mouse_event.cc
// Upstream: components/input/render_widget_host_input_event_router.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_event_handler.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_aura.cc

#ifndef MITTO_DOM_FRAME_WIDGET_H_
#define MITTO_DOM_FRAME_WIDGET_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <variant>
#include <vector>

#include "base/functional/callback.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/system_drag.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/wheel_scroller.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class DataObject;
class DragController;
class Frame;
struct DropData;
struct WebKeyboardEvent;

class FrameWidget {
 public:
  // The widget of the window whose top-level frame is `top`, which holds it.
  explicit FrameWidget(Frame& top);
  FrameWidget(const FrameWidget&) = delete;
  FrameWidget& operator=(const FrameWidget&) = delete;
  ~FrameWidget();

  // The window closes: no move that waits goes out any more, and those who wait
  // for that hear so now.
  void Close();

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
  // Whether `matches` is true of the frame of one of the moves and turns of the
  // wheel that no frame has got yet, as FrameAt() has it.
  bool HasQueuedInputFor(base::FunctionRef<bool(const Frame&)> matches) const;

  // A frame of Chrome's compositor begins, right before the main thread's.
  void BeginCompositorFrame(base::TimeTicks frame_time) {
    wheel_scroller_.BeginFrame(frame_time);
  }
  // Whether anything here asks for a frame.
  bool NeedsFrame() const {
    return HasQueuedForFrame() || wheel_scroller_.NeedsFrame();
  }
  // QueuedWebInputEvent's FilterNewEvent(): `event`, which came behind the key
  // that HandleKeyboardEvent() gets next, waits with the moves before the key
  // if it is one too. The process that gets the key may only see it there if it
  // joins the last one of its own; the others have no order with the key.
  // Returns whether it waits.
  bool JoinQueuedMoves(const WebMouseEvent& event);
  // A raw update of such a move that has none to join stays where the move was,
  // and those behind it join it there. Whether there is one, and what is called
  // once its turn has come, for the DispatchRawUpdates() behind that.
  bool HasRawUpdatesBehindKey() const {
    return !raw_updates_behind_key_.empty();
  }
  void QueueRawUpdatesBehindKey();
  // The same of a turn of the wheel that came behind other input, which goes
  // to the frame that the last one that waits goes to.
  bool JoinQueuedWheels(const WebMouseWheelEvent& event);

  // SetMouseCapture(): the topmost frame of a process, `local_root`, gets the
  // mouse while a button is down, wherever it is, if the last button went down
  // there, or no longer.
  void SetMouseCapture(Frame& local_root, bool capture);

  // BeginMainFrame() of each topmost frame of a process: tells what has come
  // under the mouse, which did not move, since the last layout or scroll.
  void RecomputeMouseHoverState();

  // While something in the process that gets a move listens for
  // pointerrawupdate, the move also gives that event. It waits for
  // DispatchRawUpdates(), which the caller of HandleMouseEvent() runs behind
  // the input that has already come, or for what sends the moves out.
  bool HasQueuedRawUpdates() const {
    return queued_raw_update_count_ > 0 || !raw_updates_.empty();
  }
  void DispatchRawUpdates();

  // Runs `done` with true once no move and no turn of the wheel waits, or with
  // false in Close().
  void CallWhenInputDispatched(base::OnceCallback<void(bool dispatched)> done);

  // InputHandlerProxy::PerformEventAttribution(): the innermost frame, of any
  // process, that an event of the mouse at `position` is for. Where frames are
  // in the window's documents, this lays them out.
  Frame& FrameAt(const gfx::PointF& position) const;

  Frame& top() const { return *top_; }

  // Page::GetDragController(), of the window.
  DragController& GetDragController();
  // StartDragging(): the document of `source` begins to drag `data` where the
  // mouse is. From now until the drag is over, no input reaches the page.
  void StartDragging(Frame& source,
                     DataObject& data,
                     DragOperationsMask operations);
  bool IsDragging() const { return system_drag_.IsActive(); }

  // What SystemDrag says of the drag, for the process of `local_root`, its
  // topmost frame. An entry comes with an event of its own, and both say what a
  // drop there would do. `modifiers` are those of WebInputEvent.
  DragOperation DragTargetDragEnter(Frame& local_root,
                                    const DropData& data,
                                    const SystemDrag::Place& place,
                                    DragOperationsMask operations,
                                    uint32_t modifiers);
  DragOperation DragTargetDragOver(Frame& local_root,
                                   const SystemDrag::Place& place,
                                   DragOperationsMask operations,
                                   uint32_t modifiers);
  // At the top left of `local_root` and of the screen without a place.
  void DragTargetDragLeave(Frame& local_root,
                           const std::optional<SystemDrag::Place>& place);
  void DragTargetDrop(Frame& local_root,
                      const DropData& data,
                      const SystemDrag::Place& place,
                      uint32_t modifiers);
  // The drag that began in the process of `local_root` is over, with what was
  // made of it.
  void DragSourceEndedAt(Frame& local_root,
                         const SystemDrag::Place& place,
                         DragOperation operation);
  void DragSourceSystemDragEnded();
  // Those who wait for the moves also wait for the drag that one began.
  void DidBeginSystemDrag() { RunWhenDispatched(); }

  // ChromeClient::NotifyPresentationTime(): runs `callback` in a task of its
  // own with the time when the display showed the next frame of the window, or
  // the one that runs now. If that frame had nothing new to show, it is the
  // time when the frame ended. As in Blink, waiting asks for no frame: the
  // callback runs once something else does.
  using PresentationCallback =
      base::OnceCallback<void(base::TimeTicks presentation_time)>;
  void NotifyPresentationTime(PresentationCallback callback);
  bool AwaitsPresentation() const { return !presentation_callbacks_.empty(); }
  // LocalFrameView::ScheduleVisualUpdateForPaintInvalidationIfNeeded(): asks
  // for a frame that may find nothing new to show, while somebody waits for
  // one.
  void ScheduleVisualUpdate();
  bool NeedsVisualUpdate() const {
    return needs_visual_update_ && AwaitsPresentation();
  }
  // The frame that began at `frame_time` ends, and has something new to show if
  // `needs_commit`.
  void DidFinishFrame(base::TimeTicks frame_time, bool needs_commit);

 private:
  // An event on its way from the browser process.
  struct RoutedEvent {
    // Makes of `sent`, whose place is in the window's viewport, the event that
    // `target` gets, the topmost frame of its process. Its place there goes by
    // where the frames are now, as the browser process works it out, whatever
    // a script moves before the event goes out.
    RoutedEvent(Frame& target, const WebMouseEvent& sent);
    // A turn of the wheel, whose target may have gone.
    RoutedEvent(base::WeakPtr<Frame> target, const WebMouseWheelEvent& sent);
    RoutedEvent(const RoutedEvent&);
    RoutedEvent(RoutedEvent&&);
    RoutedEvent& operator=(const RoutedEvent&);
    RoutedEvent& operator=(RoutedEvent&&);
    ~RoutedEvent();

    // Makes this stand for `later` too, an event of the same kind for the same
    // process, if it may.
    bool Join(const RoutedEvent& later);

    base::WeakPtr<Frame> local_root;
    std::variant<WebMouseEvent, WebMouseWheelEvent> event;
    // The innermost frame at the place of the mouse, of any process, if that
    // was looked for.
    base::WeakPtr<Frame> frame;
  };

  // PageAnimator::AssumeChangesShown() as input comes, unless what waits for
  // the display has yet to see a frame.
  void WillHandleInput();
  // WebFrameWidgetImpl::NotifyInputObservers(): input that the process of
  // `local_root` gets ends the largest paint of the focused frame's document,
  // if that frame is of this process. Only that which the mouse does by moving
  // does not, nor the end of a key, nor what a drag does.
  void NotifyInputObservers(const Frame& local_root);
  void RequestFrameForPresentation();

  WebInputEventResult HandleKeyEvent(const WebKeyboardEvent& event);
  WebInputEventResult HandleCharEvent(const WebKeyboardEvent& event);

  // Asks for a frame, and sends out what waits for it without one after 5
  // seconds: a document whose rendering waits, as for a style sheet, begins no
  // frame.
  void SetNeedsMainFrame();

  // MouseContextMenu(): the contextmenu event of the button that came up in the
  // process of `local_root`, which got `event`, for the frame of it under the
  // mouse.
  void MouseContextMenu(Frame& local_root, const WebMouseEvent& event);

  // RenderWidgetHostInputEventRouter::FindMouseEventTarget(): the topmost frame
  // of the process that gets the event: the one that has the mouse captured, or
  // `local_root`, whose document is at the place.
  Frame& FindMouseEventTarget(const WebMouseEvent& event, Frame& local_root);
  // What DispatchMouseEvent() of the router does first with an event for
  // `target`: the mouse is no longer captured once a button comes up, or none
  // is down, and goes on into `local_root`.
  void ReleaseMouseCaptureBefore(const WebMouseEvent& event,
                                 Frame& target,
                                 Frame& local_root,
                                 std::vector<RoutedEvent>& events);
  // Whether it matters which frame an event is in. Where all are of one
  // process, only the listeners of a raw update, which may ask for the moves
  // behind it and move the frames, make it matter. Goes through the frames, so
  // once for moves that are routed together.
  bool MustFindFrames() const;
  // RenderWidgetHostInputEventRouter::DispatchMouseEvent(): appends to `events`
  // what each frame gets, the target the last: the mouse is over the frame at
  // its place, or, unless `finds_frame`, over the one at the top.
  void RouteMouseEvent(const WebMouseEvent& event,
                       bool finds_frame,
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
  // and those that also give a raw update into raw_updates_ too.
  void RouteQueuedMoves();
  // Whether the process that gets `routed` gets a raw update of it.
  static bool GivesRawUpdate(const RoutedEvent& routed);
  // Whether those of CallWhenInputDispatched() still wait.
  bool HasUndispatchedInput() const {
    return HasQueuedInput() || system_drag_.IsStarting();
  }
  // Tells them if they do not.
  void RunWhenDispatched();
  // Hands `events` out. Each process has a queue of its own, where one event
  // stands for the moves that follow each other, with the place and the time of
  // the last, and one for the turns of the wheel, whatever the others got or
  // came of the other kind between them, as MainThreadEventQueueTask's
  // CoalesceWith() has it.
  void DispatchRoutedEvents(const std::vector<RoutedEvent>& events,
                            bool is_raw_update);
  // The innermost frame at the place of `routed`, or null if it has gone.
  base::WeakPtr<Frame> FrameOf(const RoutedEvent& routed) const;
  // What wheel_scroller_ sends.
  void QueueWheelEvent(const WebMouseWheelEvent& event,
                       base::WeakPtr<Frame> target);

  bool HasQueuedForFrame() const {
    return !queued_moves_.empty() || !routed_events_.empty() ||
           !raw_updates_.empty();
  }
  // The turn of the wheel in the document of `local_root`, and of those in it,
  // or in none if that has gone, and the answer to it.
  void DispatchWheelEvent(Frame* local_root, const WebMouseWheelEvent& event);
  // The event in the document of `local_root`, and of those in it.
  void DispatchMouseEvent(Frame& local_root,
                          const WebMouseEvent& event,
                          const std::vector<WebMouseEvent>& coalesced_events,
                          bool is_raw_update = false);

  // CancelDrag().
  void ForgetDrag();

  const raw_ref<Frame> top_;
  // keyPress events to be suppressed if the associated keyDown event was
  // handled.
  bool suppress_next_keypress_event_ = false;
  std::vector<WebMouseEvent> queued_moves_;
  // How many of queued_moves_, its last ones, also give a raw update.
  size_t queued_raw_update_count_ = 0;
  // Those of the moves that are routed, with what the frames get that the mouse
  // went out of or into on the way, and the turns of the wheel.
  std::vector<RoutedEvent> routed_events_;
  // The raw updates that wait, and those of QueueRawUpdatesBehindKey().
  std::vector<RoutedEvent> raw_updates_;
  std::vector<RoutedEvent> raw_updates_behind_key_;
  // The frames of the moves and the turns of the wheel that
  // DispatchRoutedEvents() has yet to hand out, the next at the end.
  std::vector<base::WeakPtr<Frame>> undelivered_targets_;
  // MainThreadEventQueue's raf_fallback_timer_.
  base::OneShotTimer raf_fallback_timer_;
  std::vector<base::OnceCallback<void(bool dispatched)>> when_dispatched_;
  // The topmost frame of the process that the last event of the mouse went to.
  base::WeakPtr<Frame> last_mouse_move_target_;
  // The one that the last button that is down went down in, and the one that
  // gets the mouse until all are up.
  base::WeakPtr<Frame> last_mouse_down_target_;
  base::WeakPtr<Frame> mouse_capture_target_;
  WebMouseEvent last_mouse_event_;
  WheelScroller wheel_scroller_;

  SystemDrag system_drag_{*this};
  cppgc::Persistent<DragController> drag_controller_;
  // What the page that the mouse is in with a drag gets of it, the operations
  // that the source allows, and what a drop there would do.
  cppgc::Persistent<DataObject> drag_data_;
  DragOperationsMask drag_operations_ = kDragOperationNone;
  uint32_t drag_modifiers_ = 0;
  DragOperation drag_operation_ = DragOperation::kNone;

  std::vector<PresentationCallback> presentation_callbacks_;
  bool needs_visual_update_ = false;
  // Whether RequestFrameForPresentation() runs at the next change of styles.
  bool observes_style_changes_ = false;
  base::WeakPtrFactory<FrameWidget> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_WIDGET_H_
