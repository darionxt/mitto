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

#include "mitto/dom/frame_widget.h"

#include <stddef.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/current_input_event.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/document.h"
#include "mitto/dom/drag_controller.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/drop_data.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/keyboard_event_manager.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/machine_cursor.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/system_drag.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {
namespace {

using event_handling_util::FindFrameAt;
using event_handling_util::HasPointerRawUpdateListeners;
using event_handling_util::HasRemoteFrames;
using event_handling_util::LocalRootOf;
using event_handling_util::PositionIn;
using event_handling_util::RunInContextOf;

// How long before a vsync a frame has to end for the display to show it then.
constexpr base::TimeDelta kPresentationDeadline = base::Milliseconds(2);

// HitTestResultForRootFramePos(), and LocalFrame::DocumentAtPoint(): the
// innermost frame of the process of `local_root` that has a node at `position`
// of the viewport of that one, or null.
Frame* FindLocalFrameAt(Frame& local_root, const gfx::PointF& position) {
  Frame* found = nullptr;
  Frame* frame = &local_root;
  while (frame && &LocalRootOf(*frame) == &local_root) {
    Frame* subframe = nullptr;
    RunInContextOf(*frame, [&](Document& document) {
      const HitTestResult result =
          event_handling_util::PerformMouseEventHitTest(
              document, position,
              HitTestRequest::kReadOnly | HitTestRequest::kActive);
      if (result.InnerNode()) {
        found = frame;
        subframe = event_handling_util::GetTargetSubframe(result);
      }
    });
    frame = subframe;
  }
  return found;
}

// The handler of the document in `frame`, or null if it has none yet.
EventHandler* EventHandlerOf(const Frame& frame) {
  const Document* const document = event_handling_util::DocumentOf(frame);
  return document ? document->ExistingEventHandler() : nullptr;
}

// The frames whose processes hold `local_root` and those around it, the
// innermost first, as the browser process has its views.
std::vector<Frame*> LocalRootsAround(Frame& local_root) {
  std::vector<Frame*> roots = {&local_root};
  while (Frame* const parent = roots.back()->Parent()) {
    roots.push_back(&LocalRootOf(*parent));
  }
  return roots;
}

// `frame`, the topmost of its process, and those under it that are so too, each
// before what is in it.
void AppendLocalRoots(Frame& frame,
                      std::vector<base::WeakPtr<Frame>>& local_roots) {
  if (&LocalRootOf(frame) == &frame) {
    local_roots.push_back(frame.GetWeakPtr());
  }
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    if (Frame* const child = frame.ChildAt(i)) {
      AppendLocalRoots(*child, local_roots);
    }
  }
}

// Whether a frame is what `event` waits for: a move or a turn of the wheel.
bool IsContinuous(
    const std::variant<WebMouseEvent, WebMouseWheelEvent>& event) {
  const auto* const mouse_event = std::get_if<WebMouseEvent>(&event);
  return !mouse_event || mouse_event->type == WebMouseEvent::Type::kMouseMove;
}

// How long moves wait for a frame at most.
constexpr base::TimeDelta kMaxRafDelay = base::Seconds(5);

}  // namespace

FrameWidget::RoutedEvent::RoutedEvent(Frame& target, const WebMouseEvent& sent)
    : local_root(target.GetWeakPtr()), event(sent) {
  std::get<WebMouseEvent>(event).position_in_widget =
      PositionIn(target, sent.position_in_widget);
}

FrameWidget::RoutedEvent::RoutedEvent(base::WeakPtr<Frame> target,
                                      const WebMouseWheelEvent& sent)
    : local_root(std::move(target)), event(sent) {
  if (local_root) {
    std::get<WebMouseWheelEvent>(event).position_in_widget =
        PositionIn(*local_root, sent.position_in_widget);
  }
}

FrameWidget::RoutedEvent::RoutedEvent(const RoutedEvent&) = default;

FrameWidget::RoutedEvent::RoutedEvent(RoutedEvent&&) = default;

FrameWidget::RoutedEvent& FrameWidget::RoutedEvent::operator=(
    const RoutedEvent&) = default;

FrameWidget::RoutedEvent& FrameWidget::RoutedEvent::operator=(RoutedEvent&&) =
    default;

FrameWidget::RoutedEvent::~RoutedEvent() = default;

bool FrameWidget::RoutedEvent::Join(const RoutedEvent& later) {
  if (auto* const wheel = std::get_if<WebMouseWheelEvent>(&event)) {
    const auto& later_wheel = std::get<WebMouseWheelEvent>(later.event);
    if (!wheel->CanCoalesce(later_wheel)) {
      return false;
    }
    wheel->Coalesce(later_wheel);
  } else {
    if (!std::get<WebMouseEvent>(event).CanCoalesce(
            std::get<WebMouseEvent>(later.event))) {
      return false;
    }
    event = later.event;
  }
  frame = later.frame;
  return true;
}

FrameWidget::FrameWidget(Frame& top)
    : top_(top),
      wheel_scroller_(top,
                      base::BindRepeating(&FrameWidget::QueueWheelEvent,
                                          base::Unretained(this))) {}

FrameWidget::~FrameWidget() = default;

void FrameWidget::Close() {
  raf_fallback_timer_.Stop();
  queued_moves_.clear();
  queued_raw_update_count_ = 0;
  routed_events_.clear();
  raw_updates_.clear();
  raw_updates_behind_key_.clear();
  system_drag_.Cancel();
  ForgetDrag();
  drag_controller_ = nullptr;
  wheel_scroller_.Reset();
  for (base::OnceCallback<void(bool)>& done :
       std::exchange(when_dispatched_, {})) {
    std::move(done).Run(/*dispatched=*/false);
  }
}

WebInputEventResult FrameWidget::HandleKeyboardEvent(
    const WebKeyboardEvent& event) {
  if (IsDragging()) {
    system_drag_.HandleKeyboardEvent(event);
    return WebInputEventResult::kHandledSuppressed;
  }
  WillHandleInput();
  // The browser process decides whether the key hides the cursor as it sends
  // it, and the page hears of that behind what came before the key.
  bool hides_cursor = false;
  RunInContextOf(top_->GetFocusController().FocusedOrMainFrame(),
                 [&event, &hides_cursor](Document& document) {
                   hides_cursor = machine_cursor::IsHiddenBy(event, document);
                 });
  // What came before a key goes out before it.
  DispatchRafAlignedInput();
  if (hides_cursor) {
    machine_cursor::Hide();
  }
  if (IsDragging()) {
    // One of the moves that waited has begun it.
    system_drag_.HandleKeyboardEvent(event);
    return WebInputEventResult::kHandledSuppressed;
  }
  const CurrentInputEvent::Scope current_input_event(event);
  if (event.type != WebKeyboardEvent::Type::kKeyUp) {
    NotifyInputObservers(
        LocalRootOf(top_->GetFocusController().FocusedOrMainFrame()));
  }
  if (event.type == WebKeyboardEvent::Type::kRawKeyDown) {
    // WidgetEventHandler::HandleInputEvent(), of the widget that has the focus.
    const Document* const document = event_handling_util::DocumentOf(
        LocalRootOf(top_->GetFocusController().FocusedOrMainFrame()));
    if (LayoutShiftTracker* const tracker =
            document ? document->GetLayoutShiftTracker() : nullptr) {
      tracker->NotifyKeyDown(event.time_stamp);
    }
  }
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
  if (result != WebInputEventResult::kNotHandled) {
    return result;
  }

  const uint32_t input_modifiers =
      event.modifiers & WebInputEvent::kInputModifiers;
  const bool is_unmodified_menu_key =
      !input_modifiers && event.windows_key_code == VKEY_APPS;
  const bool is_shift_f10 = input_modifiers == WebInputEvent::kShiftKey &&
                            event.windows_key_code == VKEY_F10;
  if ((is_unmodified_menu_key &&
       event.type == WebKeyboardEvent::Type::kKeyUp) ||
      (is_shift_f10 && event.type == WebKeyboardEvent::Type::kRawKeyDown)) {
    // WebViewImpl::SendContextMenuEvent().
    RunInContextOf(top_->GetFocusController().FocusedOrMainFrame(),
                   [](Document& document) {
                     // Firefox reveal focus based on "keydown" event but not
                     // "contextmenu" event, we match FF.
                     if (Element* const focused = document.FocusedElement()) {
                       focused->ScrollIntoViewIfNeeded(std::nullopt);
                     }
                     document.EnsureEventHandler().ShowNonLocatedContextMenu();
                   });
    return WebInputEventResult::kHandledSystem;
  }

  return WebInputEventResult::kNotHandled;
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

void FrameWidget::HandleMouseEvent(const WebMouseEvent& event) {
  machine_cursor::SetHasButtonDown(event.HasButtonDown());
  if (event.type != WebMouseEvent::Type::kMouseLeave) {
    machine_cursor::Show();
  }
  last_mouse_event_ = event;
  if (IsDragging()) {
    system_drag_.HandleMouseEvent(event);
    return;
  }
  WillHandleInput();
  if (event.type == WebMouseEvent::Type::kMouseMove) {
    if (HasPointerRawUpdateListeners(*top_, /*in_any_process=*/true)) {
      ++queued_raw_update_count_;
    }
    queued_moves_.push_back(event);
    SetNeedsMainFrame();
    return;
  }
  DispatchRafAlignedInput();
  const CurrentInputEvent::Scope current_input_event(event);
  std::vector<RoutedEvent> events;
  // No frame below the top is where the mouse is that left the window.
  RouteMouseEvent(
      event,
      /*finds_frame=*/event.type != WebMouseEvent::Type::kMouseLeave &&
          MustFindFrames(),
      events);
  std::vector<RoutedEvent> raw_updates;
  std::ranges::copy_if(events, std::back_inserter(raw_updates),
                       &GivesRawUpdate);
  DispatchRoutedEvents(raw_updates, /*is_raw_update=*/true);
  const RoutedEvent& routed = events.back();
  const EventHandler* const routed_handler =
      routed.local_root ? EventHandlerOf(*routed.local_root) : nullptr;
  const bool is_captured =
      routed_handler && routed_handler->HasEmbeddedObjectWithMouse();
  DispatchRoutedEvents(events, /*is_raw_update=*/false);
  if (EventHandler* const top_handler = EventHandlerOf(*top_);
      top_handler && event.type == WebMouseEvent::Type::kMouseUp) {
    // RenderWidgetHostViewAura::OnCaptureLost(): the window no longer has the
    // mouse. Only the topmost frame's process is told, wherever the event went.
    top_handler->MouseCaptureLost();
  }
  if (IsDragging()) {
    // One of the moves that waited has begun it.
    system_drag_.HandleMouseEvent(event);
    return;
  }
  // Dispatch the contextmenu event regardless of if the click was swallowed. On
  // Windows, it comes on mouse up, but none for an event that an embedded
  // object had captured.
  if (event.type == WebMouseEvent::Type::kMouseUp &&
      event.button == WebPointerProperties::Button::kRight &&
      routed.local_root && !is_captured) {
    MouseContextMenu(*routed.local_root, std::get<WebMouseEvent>(routed.event));
  }
}

void FrameWidget::HandleWheelEvent(const WebMouseWheelEvent& event) {
  // The system has the mouse in a drag, with its wheel.
  if (IsDragging()) {
    return;
  }
  machine_cursor::Show();
  wheel_scroller_.HandleWheelEvent(event);
}

void FrameWidget::QueueWheelEvent(const WebMouseWheelEvent& event,
                                  base::WeakPtr<Frame> target) {
  // The moves that wait came before it.
  RouteQueuedMoves();
  routed_events_.emplace_back(std::move(target), event).frame =
      FrameAt(event.position_in_widget).GetWeakPtr();
  SetNeedsMainFrame();
}

void FrameWidget::SetMouseCapture(Frame& local_root, bool capture) {
  if (capture) {
    // A frame should only be able to capture the mouse if it was the target of
    // the last mouse down event. This prevents malicious frames (e.g. OOPIFs or
    // Fenced Frames) from hijacking mouse events intended for other frames.
    if (last_mouse_down_target_.get() == &local_root) {
      mouse_capture_target_ = local_root.GetWeakPtr();
    }
    return;
  }
  if (mouse_capture_target_.get() == &local_root) {
    mouse_capture_target_ = nullptr;
  }
}

void FrameWidget::MouseContextMenu(Frame& local_root,
                                   const WebMouseEvent& event) {
  // Find the right target frame. See issue 1186900.
  Frame* target_frame = FindLocalFrameAt(local_root, event.position_in_widget);
  if (!target_frame) {
    target_frame = &top_->GetFocusController().FocusedOrMainFrame();
    if (&LocalRootOf(*target_frame) != &local_root) {
      return;
    }
  }
  RunInContextOf(*target_frame, [&event](Document& document) {
    document.EnsureEventHandler().SendContextMenuEvent(
        event, /*override_target_element=*/nullptr);
  });
}

Frame& FrameWidget::FindMouseEventTarget(const WebMouseEvent& event,
                                         Frame& local_root) {
  // Ignore mouse_capture_target_ if there are no mouse buttons currently down
  // because this is only for the purpose of dragging.
  if (mouse_capture_target_ &&
      (event.type == WebMouseEvent::Type::kMouseUp || event.HasButtonDown())) {
    return *mouse_capture_target_;
  }
  return local_root;
}

void FrameWidget::ReleaseMouseCaptureBefore(const WebMouseEvent& event,
                                            Frame& target,
                                            Frame& local_root,
                                            std::vector<RoutedEvent>& events) {
  // Implicitly release any capture when a MouseUp arrives, so that if any
  // events arrive before the renderer can explicitly release capture, we can
  // target those correctly. This also releases if there are no mouse buttons
  // down.
  if (event.type == WebMouseEvent::Type::kMouseDown ||
      (event.type != WebMouseEvent::Type::kMouseUp && event.HasButtonDown())) {
    return;
  }
  last_mouse_down_target_ = nullptr;
  if (!mouse_capture_target_) {
    return;
  }
  mouse_capture_target_ = nullptr;

  // Since capture is being lost it is possible that MouseMoves over a hit test
  // region might have been going to a different region.
  if (&local_root != &target) {
    SendMouseEnterOrLeaveEvents(event, local_root,
                                WebInputEvent::kRelativeMotionEvent,
                                /*include_target=*/true, events);
  }
}

void FrameWidget::SetNeedsMainFrame() {
  if (!raf_fallback_timer_.IsRunning()) {
    EventLoop* const event_loop = EventLoop::Get();
    CHECK(event_loop);
    raf_fallback_timer_.SetTaskRunner(
        event_loop->TaskRunner(TaskType::kMainThreadTaskQueueCompositor));
    raf_fallback_timer_.Start(
        FROM_HERE, kMaxRafDelay,
        base::BindOnce(&FrameWidget::DispatchRafAlignedInput,
                       base::Unretained(this)));
  }
  top_->GetPageAnimator().ScheduleAnimationIfNeeded();
}

void FrameWidget::DispatchRawUpdates() {
  if (HasQueuedRawUpdates()) {
    RouteQueuedMoves();
    DispatchRoutedEvents(std::exchange(raw_updates_, {}),
                         /*is_raw_update=*/true);
    RunWhenDispatched();
  }
}

void FrameWidget::QueueRawUpdatesBehindKey() {
  std::ranges::move(std::exchange(raw_updates_behind_key_, {}),
                    std::back_inserter(raw_updates_));
}

// static
bool FrameWidget::GivesRawUpdate(const RoutedEvent& routed) {
  const auto* const event = std::get_if<WebMouseEvent>(&routed.event);
  return event && event->type == WebMouseEvent::Type::kMouseMove &&
         routed.local_root &&
         HasPointerRawUpdateListeners(*routed.local_root,
                                      /*in_any_process=*/false);
}

void FrameWidget::RouteQueuedMoves() {
  const std::vector<WebMouseEvent> moves = std::exchange(queued_moves_, {});
  if (moves.empty()) {
    return;
  }
  const size_t first_raw_update =
      moves.size() - std::exchange(queued_raw_update_count_, 0);
  const bool finds_frames = MustFindFrames();
  for (size_t i = 0; i < moves.size(); ++i) {
    const size_t begin = routed_events_.size();
    RouteMouseEvent(moves[i], finds_frames, routed_events_);
    if (i >= first_raw_update) {
      std::copy_if(routed_events_.begin() + begin, routed_events_.end(),
                   std::back_inserter(raw_updates_), &GivesRawUpdate);
    }
  }
}

void FrameWidget::DispatchRafAlignedInput() {
  raf_fallback_timer_.Stop();
  RouteQueuedMoves();
  // HandleEventResampling(): a raw update that goes out in its turn, and not
  // ahead of the moves, ends the line that the predictor of its process
  // follows.
  for (const RoutedEvent& raw_update : raw_updates_) {
    Document* const document =
        raw_update.local_root
            ? event_handling_util::DocumentOf(*raw_update.local_root)
            : nullptr;
    if (document) {
      document->EnsureEventHandler().ResetPrediction();
    }
  }
  DispatchRawUpdates();
  // What script does may bring more, for the next frame.
  DispatchRoutedEvents(std::exchange(routed_events_, {}),
                       /*is_raw_update=*/false);
  RunWhenDispatched();
}

void FrameWidget::RunWhenDispatched() {
  if (!HasUndispatchedInput()) {
    for (base::OnceCallback<void(bool)>& done :
         std::exchange(when_dispatched_, {})) {
      std::move(done).Run(/*dispatched=*/true);
    }
  }
}

void FrameWidget::CallWhenInputDispatched(
    base::OnceCallback<void(bool dispatched)> done) {
  if (!HasUndispatchedInput()) {
    std::move(done).Run(/*dispatched=*/true);
    return;
  }
  when_dispatched_.push_back(std::move(done));
}

bool FrameWidget::JoinQueuedMoves(const WebMouseEvent& event) {
  if (event.type != WebMouseEvent::Type::kMouseMove || IsDragging()) {
    return false;
  }
  RouteQueuedMoves();
  // What the routing below changes, for the event to go through it again.
  const base::WeakPtr<Frame> last_move_target = last_mouse_move_target_;
  const base::WeakPtr<Frame> last_down_target = last_mouse_down_target_;
  const base::WeakPtr<Frame> capture_target = mouse_capture_target_;
  std::vector<RoutedEvent> events;
  RouteMouseEvent(event, MustFindFrames(), events);

  const Frame* const key_root =
      &LocalRootOf(top_->GetFocusController().FocusedOrMainFrame());
  const auto is_for_key = [key_root](const RoutedEvent& routed) {
    return routed.local_root.get() == key_root;
  };
  // Each process gets one event of a move at most.
  const auto for_key = std::ranges::find_if(events, is_for_key);
  if (for_key != events.end()) {
    const auto last = std::find_if(
        routed_events_.rbegin(), routed_events_.rend(),
        [&is_for_key](const RoutedEvent& routed) {
          return is_for_key(routed) &&
                 std::holds_alternative<WebMouseEvent>(routed.event);
        });
    if (last == routed_events_.rend() ||
        !std::get<WebMouseEvent>(last->event)
             .CanCoalesce(std::get<WebMouseEvent>(for_key->event))) {
      last_mouse_move_target_ = last_move_target;
      last_mouse_down_target_ = last_down_target;
      mouse_capture_target_ = capture_target;
      return false;
    }
  }

  for (const RoutedEvent& routed : events) {
    if (GivesRawUpdate(routed)) {
      const bool stays_behind =
          is_for_key(routed) && std::ranges::none_of(raw_updates_, is_for_key);
      (stays_behind ? raw_updates_behind_key_ : raw_updates_).push_back(routed);
    }
  }
  std::ranges::move(events, std::back_inserter(routed_events_));
  last_mouse_event_ = event;
  return true;
}

bool FrameWidget::JoinQueuedWheels(const WebMouseWheelEvent& event) {
  const auto last = std::find_if(
      routed_events_.rbegin(), routed_events_.rend(),
      [](const RoutedEvent& routed) {
        return std::holds_alternative<WebMouseWheelEvent>(routed.event);
      });
  const bool joins = last != routed_events_.rend() &&
                     wheel_scroller_.WouldJoin(
                         std::get<WebMouseWheelEvent>(last->event), event);
  if (joins) {
    wheel_scroller_.HandleWheelEvent(event);
  }
  return joins;
}

bool FrameWidget::HasQueuedInputFor(
    base::FunctionRef<bool(const Frame&)> matches) const {
  const auto is_for_match = [&](const base::WeakPtr<Frame>& frame) {
    return frame && matches(*frame);
  };
  return std::ranges::any_of(undelivered_targets_, is_for_match) ||
         std::ranges::any_of(routed_events_,
                             [&](const RoutedEvent& routed) {
                               return IsContinuous(routed.event) &&
                                      is_for_match(FrameOf(routed));
                             }) ||
         std::ranges::any_of(queued_moves_, [&](const WebMouseEvent& move) {
           return matches(FrameAt(move.position_in_widget));
         });
}

Frame& FrameWidget::FrameAt(const gfx::PointF& position) const {
  return FindFrameAt(*top_, position);
}

bool FrameWidget::MustFindFrames() const {
  return HasPointerRawUpdateListeners(*top_, /*in_any_process=*/true) ||
         HasRemoteFrames(*top_);
}

void FrameWidget::RouteMouseEvent(const WebMouseEvent& event,
                                  bool finds_frame,
                                  std::vector<RoutedEvent>& events) {
  // FindViewAtLocation() with RenderWidgetTargeter's answer.
  Frame* const frame =
      finds_frame ? &FrameAt(event.position_in_widget) : nullptr;
  Frame& local_root = frame ? LocalRootOf(*frame) : *top_;
  Frame& target = FindMouseEventTarget(event, local_root);
  const size_t begin = events.size();
  ReleaseMouseCaptureBefore(event, target, local_root, events);
  if (event.type == WebMouseEvent::Type::kMouseDown) {
    last_mouse_down_target_ = target.GetWeakPtr();
  }
  if (event.type == WebMouseEvent::Type::kMouseLeave ||
      event.type == WebMouseEvent::Type::kMouseMove) {
    // The window's frame at its top gets a leave once those that the mouse was
    // in below it have theirs.
    SendMouseEnterOrLeaveEvents(event, target, WebInputEvent::kNoModifiers,
                                /*include_target=*/false, events);
  }
  events.emplace_back(target, event);
  if (frame) {
    for (size_t i = begin; i < events.size(); ++i) {
      events[i].frame = frame->GetWeakPtr();
    }
  }
}

void FrameWidget::SendMouseEnterOrLeaveEvents(
    const WebMouseEvent& event,
    Frame& target,
    WebInputEvent::Modifiers extra_modifiers,
    bool include_target,
    std::vector<RoutedEvent>& events) {
  // Without one, as the frame that had the mouse is gone, every frame from the
  // top down is entered, where the browser process goes on from its parent.
  Frame* const last_target = last_mouse_move_target_
                                 ? &LocalRootOf(*last_mouse_move_target_)
                                 : nullptr;
  last_mouse_move_target_ = target.GetWeakPtr();
  if (last_target == &target && !include_target) {
    return;
  }

  // Finding the LCA uses a standard approach. We build vectors of the
  // ancestors of each node up to the root, and then remove common ancestors.
  std::vector<Frame*> entered_views = LocalRootsAround(target);
  std::vector<Frame*> exited_views;
  if (last_target) {
    exited_views = LocalRootsAround(*last_target);
  }
  Frame* common_ancestor = nullptr;
  while (!entered_views.empty() && !exited_views.empty() &&
         entered_views.back() == exited_views.back()) {
    common_ancestor = entered_views.back();
    entered_views.pop_back();
    exited_views.pop_back();
  }

  WebMouseEvent mouse_leave = event;
  mouse_leave.modifiers |= extra_modifiers;
  mouse_leave.type = WebMouseEvent::Type::kMouseLeave;
  WebMouseEvent mouse_move = event;
  mouse_move.modifiers |= extra_modifiers;
  mouse_move.type = WebMouseEvent::Type::kMouseMove;
  // Send MouseLeaves.
  for (Frame* const view : exited_views) {
    events.emplace_back(*view, mouse_leave);
  }
  // The ancestor might need to trigger MouseOut handlers.
  if (common_ancestor && (include_target || common_ancestor != &target)) {
    events.emplace_back(*common_ancestor, mouse_move);
  }
  // Send MouseMoves to trigger MouseEnter handlers.
  for (Frame* const view : entered_views) {
    if (view != &target || include_target) {
      events.emplace_back(*view, mouse_move);
    }
  }
}

void FrameWidget::DispatchRoutedEvents(const std::vector<RoutedEvent>& events,
                                       bool is_raw_update) {
  // What goes out, each at the place of the first event that it stands for,
  // before any script runs, and for a move what it stands for.
  std::vector<RoutedEvent> joined;
  std::vector<std::vector<WebMouseEvent>> coalesced_events;
  std::vector<bool> has_joined(events.size());
  for (size_t i = 0; i < events.size(); ++i) {
    if (has_joined[i]) {
      continue;
    }
    RoutedEvent& routed = joined.emplace_back(events[i]);
    std::vector<WebMouseEvent>& moves = coalesced_events.emplace_back();
    if (const auto* const event = std::get_if<WebMouseEvent>(&routed.event);
        event && IsContinuous(routed.event)) {
      moves.push_back(*event);
    }
    for (size_t next = i + 1; next < events.size(); ++next) {
      const RoutedEvent& later = events[next];
      if (later.event.index() != routed.event.index() ||
          later.local_root.get() != routed.local_root.get()) {
        continue;
      }
      if (!routed.Join(later)) {
        break;
      }
      if (const auto* const event = std::get_if<WebMouseEvent>(&later.event)) {
        moves.push_back(*event);
      }
      has_joined[next] = true;
    }
  }

  // By where the frames were as the events were routed. The next to go out is
  // the last. Nobody asks for the first of all, as no script runs before it.
  // routed_events_ still has those whose raw updates go out.
  for (size_t i = is_raw_update ? 0 : joined.size(); i > 0; --i) {
    const RoutedEvent& routed = joined[i - 1];
    if (IsContinuous(routed.event)) {
      undelivered_targets_.push_back(i == 1 ? nullptr : FrameOf(routed));
    }
  }
  for (size_t i = 0; i < joined.size(); ++i) {
    const RoutedEvent& routed = joined[i];
    if (!is_raw_update && IsContinuous(routed.event)) {
      undelivered_targets_.pop_back();
    }
    if (const auto* const event =
            std::get_if<WebMouseWheelEvent>(&routed.event)) {
      DispatchWheelEvent(routed.local_root.get(), *event);
    } else if (Frame* const local_root = routed.local_root.get()) {
      DispatchMouseEvent(*local_root, std::get<WebMouseEvent>(routed.event),
                         coalesced_events[i], is_raw_update);
    }
  }
}

base::WeakPtr<Frame> FrameWidget::FrameOf(const RoutedEvent& routed) const {
  if (routed.frame || routed.frame.WasInvalidated()) {
    return routed.frame;
  }
  // Nobody has looked for it where all frames are of one process, and the place
  // is that in the window.
  return FrameAt(std::visit(
                     [](const WebMouseEvent& event) -> const gfx::PointF& {
                       return event.position_in_widget;
                     },
                     routed.event))
      .GetWeakPtr();
}

void FrameWidget::DispatchWheelEvent(Frame* local_root,
                                     const WebMouseWheelEvent& event) {
  WebInputEventResult result = WebInputEventResult::kNotHandled;
  if (IsDragging()) {
    // If a drag-and-drop operation is in progress, ignore input events.
    result = WebInputEventResult::kHandledSuppressed;
  } else if (local_root) {
    RunInContextOf(*local_root, [&](Document& document) {
      result = document.EnsureEventHandler().HandleWheelEvent(event);
    });
  }
  if (event.is_blocking) {
    wheel_scroller_.DidHandleBlockingEvent(
        /*consumed=*/result != WebInputEventResult::kNotHandled);
  }
}

void FrameWidget::RecomputeMouseHoverState() {
  std::vector<base::WeakPtr<Frame>> local_roots;
  AppendLocalRoots(*top_, local_roots);
  for (const base::WeakPtr<Frame>& local_root : local_roots) {
    const Document* const document =
        local_root ? event_handling_util::DocumentOf(*local_root) : nullptr;
    if (document && document->ExistingEventHandler()) {
      RunInContextOf(*local_root, [](Document& shown) {
        shown.EnsureEventHandler().RecomputeMouseHoverStateIfNeeded();
      });
    }
  }
}

void FrameWidget::DispatchMouseEvent(
    Frame& local_root,
    const WebMouseEvent& event,
    const std::vector<WebMouseEvent>& coalesced_events,
    bool is_raw_update) {
  // If a drag-and-drop operation is in progress, ignore input events.
  if (IsDragging()) {
    return;
  }
  if (event.IsButton()) {
    NotifyInputObservers(local_root);
  }
  RunInContextOf(local_root, [&](Document& document) {
    // The release that ends a drag is the system's, so that the tracker takes
    // the button for pressed after it, as Blink's does.
    // It counts the buttons before the document renders, too.
    if (event.type == WebMouseEvent::Type::kMouseDown) {
      document.EnsureLayoutShiftTracker().NotifyMouseDown(event.time_stamp);
    } else if (event.type == WebMouseEvent::Type::kMouseUp) {
      document.EnsureLayoutShiftTracker().NotifyMouseUp(event.time_stamp);
    }
    EventHandler& event_handler = document.EnsureEventHandler();
    if (is_raw_update) {
      event_handler.HandlePointerRawUpdate(event, coalesced_events);
    } else {
      event_handler.HandleQueuedMouseEvent(event, coalesced_events);
    }
  });
}

DragController& FrameWidget::GetDragController() {
  if (!drag_controller_) {
    drag_controller_ = bindings::MakeGarbageCollected<DragController>();
  }
  return *drag_controller_;
}

void FrameWidget::StartDragging(Frame& source,
                                DataObject& data,
                                DragOperationsMask operations) {
  system_drag_.Start(source, DropData(data), operations, last_mouse_event_);
}

DragOperation FrameWidget::DragTargetDragEnter(Frame& local_root,
                                               const DropData& data,
                                               const SystemDrag::Place& place,
                                               DragOperationsMask operations,
                                               uint32_t modifiers) {
  drag_data_ = data.ToDataObject();
  return DragTargetDragOver(local_root, place, operations, modifiers);
}

DragOperation FrameWidget::DragTargetDragOver(Frame& local_root,
                                              const SystemDrag::Place& place,
                                              DragOperationsMask operations,
                                              uint32_t modifiers) {
  WillHandleInput();
  drag_operations_ = operations;
  drag_modifiers_ = modifiers;
  const DragData drag_data = {
      .platform_data = drag_data_.Get(),
      .client_position = PositionIn(local_root, place.client),
      .global_position = place.screen,
      .source_operation_mask = operations,
      .modifiers = modifiers};
  Frame* const frame = FindLocalFrameAt(local_root, drag_data.client_position);
  DragOperation operation = DragOperation::kNone;
  RunInContextOf(local_root, [&](Document& document) {
    operation = GetDragController().DragEnteredOrUpdated(
        drag_data, document,
        frame ? event_handling_util::DocumentOf(*frame) : nullptr);
  });
  // Mask the drag operation against the drag source's allowed
  // operations.
  if (!(static_cast<DragOperationsMask>(operation) & operations)) {
    operation = DragOperation::kNone;
  }
  drag_operation_ = operation;
  return operation;
}

void FrameWidget::DragTargetDragLeave(
    Frame& local_root,
    const std::optional<SystemDrag::Place>& place) {
  if (drag_data_) {
    WillHandleInput();
    const DragData drag_data = {
        .platform_data = drag_data_.Get(),
        .client_position =
            place ? PositionIn(local_root, place->client) : gfx::PointF(),
        .global_position = place ? place->screen : gfx::PointF(),
        .source_operation_mask = drag_operations_,
        .modifiers = drag_modifiers_};
    RunInContextOf(local_root, [&](Document& document) {
      GetDragController().DragExited(drag_data, document);
    });
  }
  ForgetDrag();
}

void FrameWidget::DragTargetDrop(Frame& local_root,
                                 const DropData& data,
                                 const SystemDrag::Place& place,
                                 uint32_t modifiers) {
  if (drag_operation_ == DragOperation::kNone) {
    DragTargetDragLeave(local_root, place);
    return;
  }
  WillHandleInput();
  drag_data_ = data.ToDataObject();
  const DragData drag_data = {
      .platform_data = drag_data_.Get(),
      .client_position = PositionIn(local_root, place.client),
      .global_position = place.screen,
      .source_operation_mask = drag_operations_,
      .modifiers = modifiers};
  Frame* const frame = FindLocalFrameAt(local_root, drag_data.client_position);
  RunInContextOf(local_root, [&](Document& document) {
    GetDragController().PerformDrop(
        drag_data, document,
        frame ? event_handling_util::DocumentOf(*frame) : nullptr,
        drag_operation_);
  });
  ForgetDrag();
}

void FrameWidget::DragSourceEndedAt(Frame& local_root,
                                    const SystemDrag::Place& place,
                                    DragOperation operation) {
  WillHandleInput();
  WebMouseEvent fake_mouse_move;
  fake_mouse_move.button = WebPointerProperties::Button::kLeft;
  fake_mouse_move.time_stamp = base::TimeTicks::Now();
  fake_mouse_move.position_in_widget = PositionIn(local_root, place.client);
  fake_mouse_move.position_in_screen = place.screen;
  RunInContextOf(local_root, [&](Document& document) {
    document.EnsureEventHandler().DragSourceEndedAt(fake_mouse_move, operation);
  });
}

void FrameWidget::DragSourceSystemDragEnded() {
  ForgetDrag();
  GetDragController().DragEnded();
}

void FrameWidget::ForgetDrag() {
  drag_data_ = nullptr;
  drag_operation_ = DragOperation::kNone;
}

void FrameWidget::NotifyPresentationTime(PresentationCallback callback) {
  presentation_callbacks_.push_back(std::move(callback));
  RequestFrameForPresentation();
}

void FrameWidget::ScheduleVisualUpdate() {
  needs_visual_update_ = true;
  if (AwaitsPresentation()) {
    top_->GetPageAnimator().ScheduleVisualUpdate();
  }
}

void FrameWidget::RequestFrameForPresentation() {
  if (!AwaitsPresentation()) {
    return;
  }
  top_->GetPageAnimator().ScheduleVisualUpdate();
  if (!observes_style_changes_) {
    observes_style_changes_ = true;
    RunAtNextStyleChange(base::BindOnce(
        [](base::WeakPtr<FrameWidget> widget) {
          if (widget) {
            widget->observes_style_changes_ = false;
            widget->RequestFrameForPresentation();
          }
        },
        weak_factory_.GetWeakPtr()));
  }
}

void FrameWidget::DidFinishFrame(base::TimeTicks frame_time,
                                 bool needs_commit) {
  needs_visual_update_ = false;
  if (!AwaitsPresentation()) {
    return;
  }
  // Without a commit, ProxyMain breaks the promises of the frame at its end.
  const base::TimeTicks now = base::TimeTicks::Now();
  base::TimeTicks presentation_time = now;
  base::TimeDelta delay;
  if (const Window* const window = top_->DomWindow(); window && needs_commit) {
    // The display shows it at the first vsync that comes 2 ms or more after its
    // end, which its process hears at the next. Measured with Chrome 157 on
    // Windows 11 at 60 Hz, 2026-12.
    const base::TimeDelta vsync_interval =
        base::Hertz(window->Start().refresh_rate);
    presentation_time = (now + kPresentationDeadline)
                            .SnappedToNextTick(frame_time, vsync_interval);
    delay = presentation_time + vsync_interval - now;
  }
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  for (PresentationCallback& callback :
       std::exchange(presentation_callbacks_, {})) {
    event_loop->TaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(
            FROM_HERE, base::BindOnce(std::move(callback), presentation_time),
            delay);
  }
}

void FrameWidget::NotifyInputObservers(const Frame& local_root) {
  Frame& focused = top_->GetFocusController().FocusedOrMainFrame();
  Document* const document = &LocalRootOf(focused) == &local_root
                                 ? event_handling_util::DocumentOf(focused)
                                 : nullptr;
  if (document) {
    document->DidGetInput();
  }
}

void FrameWidget::WillHandleInput() {
  if (!AwaitsPresentation()) {
    needs_visual_update_ = false;
    top_->GetPageAnimator().AssumeChangesShown();
  }
}

}  // namespace mitto
