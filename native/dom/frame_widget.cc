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

#include "mitto/dom/frame_widget.h"

#include <stddef.h>

#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/keyboard_event_manager.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {
namespace {

// Whether SetHasPointerRawUpdateEventHandlers() was called, on the main thread,
// which alone has nodes and windows.
bool g_has_pointerrawupdate_handlers = false;

// How long before a vsync a frame has to end for the display to show it then.
constexpr base::TimeDelta kPresentationDeadline = base::Milliseconds(2);

using event_handling_util::LocalRootOf;

// Whether a frame under `frame` is in another process than its parent.
bool HasRemoteFrames(const Frame& frame) {
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    Frame* const child = frame.ChildAt(i);
    if (child && (&LocalRootOf(*child) == child || HasRemoteFrames(*child))) {
      return true;
    }
  }
  return false;
}

// Runs `run` with the document of `frame`, in the context of its window, if it
// has both. A hit test needs the context as much as an event does: it may lay
// the document out and start what its boxes load.
void RunInContextOf(const Frame& frame,
                    base::FunctionRef<void(Document&)> run) {
  Document* const document = event_handling_util::DocumentOf(frame);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!document ||
      !ExecutionContext::V8ContextOf(isolate, document->DefaultView())
           .ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  run(*document);
}

// FindViewAtLocation(): the topmost frame of the process whose document is at
// the place of the event.
Frame& FindLocalRootAt(Frame& top, const WebMouseEvent& event) {
  if (!HasRemoteFrames(top)) {
    return top;
  }
  Frame* frame = &top;
  while (true) {
    Frame* subframe = nullptr;
    RunInContextOf(*frame, [&](Document& document) {
      subframe = event_handling_util::GetTargetSubframe(
          event_handling_util::PerformMouseEventHitTest(
              document, event.position_in_widget,
              HitTestRequest::kReadOnly | HitTestRequest::kMove));
    });
    if (!subframe) {
      return LocalRootOf(*frame);
    }
    frame = subframe;
  }
}

// HitTestResultForRootFramePos(): the innermost frame of the process of
// `local_root` that has a node at the place of the event, or null.
Frame* FindLocalFrameAt(Frame& local_root, const WebMouseEvent& event) {
  Frame* found = nullptr;
  Frame* frame = &local_root;
  while (frame && &LocalRootOf(*frame) == &local_root) {
    Frame* subframe = nullptr;
    RunInContextOf(*frame, [&](Document& document) {
      const HitTestResult result =
          event_handling_util::PerformMouseEventHitTest(
              document, event.position_in_widget,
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

// Runs `run` with the event handler of the document of `frame`, in the context
// of its window, if it has both.
void RunWithEventHandlerOf(const Frame& frame,
                           base::FunctionRef<void(EventHandler&)> run) {
  RunInContextOf(frame, [&run](Document& document) {
    run(document.EnsureEventHandler());
  });
}

// WebInputEvent's CanCoalesce() of two moves.
bool CanCoalesce(const WebMouseEvent& event, const WebMouseEvent& last) {
  return event.type == last.type && event.modifiers == last.modifiers;
}

}  // namespace

FrameWidget::FrameWidget(Frame& top) : top_(top) {}

FrameWidget::~FrameWidget() {
  for (base::OnceCallback<void(bool)>& done : when_dispatched_) {
    std::move(done).Run(/*dispatched=*/false);
  }
}

WebInputEventResult FrameWidget::HandleKeyboardEvent(
    const WebKeyboardEvent& event) {
  WillHandleInput();
  // What came before a key goes out before it.
  DispatchRafAlignedInput();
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
    RunWithEventHandlerOf(top_->GetFocusController().FocusedOrMainFrame(),
                          [](EventHandler& event_handler) {
                            event_handler.ShowNonLocatedContextMenu();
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
  WillHandleInput();
  if (event.type == WebMouseEvent::Type::kMouseMove) {
    if (g_has_pointerrawupdate_handlers) {
      queued_raw_updates_.push_back(event);
    }
    queued_moves_.push_back(event);
    // SetNeedsMainFrame().
    top_->GetPageAnimator().ScheduleAnimationIfNeeded();
    return;
  }
  DispatchRafAlignedInput();
  const base::WeakPtr<Frame> target = FindMouseEventTarget(event).GetWeakPtr();
  if (event.type == WebMouseEvent::Type::kMouseDown) {
    last_mouse_down_target_ = target;
  }
  ReleaseMouseCaptureBefore(event, *target);
  if (!target) {
    return;
  }
  if (event.type == WebMouseEvent::Type::kMouseLeave) {
    // The window's frame at its top gets it once those that the mouse was in
    // below it have theirs.
    SendMouseEnterOrLeaveEvents(event, *target);
    if (!target) {
      return;
    }
  }
  DispatchMouseEvent(*target, event, /*coalesced_events=*/{});
  // Dispatch the contextmenu event regardless of if the click was swallowed. On
  // Windows, it comes on mouse up.
  if (target && event.type == WebMouseEvent::Type::kMouseUp &&
      event.button == WebPointerProperties::Button::kRight) {
    MouseContextMenu(*target, event);
  }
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
  Frame* target_frame = FindLocalFrameAt(local_root, event);
  if (!target_frame) {
    target_frame = &top_->GetFocusController().FocusedOrMainFrame();
    if (&LocalRootOf(*target_frame) != &local_root) {
      return;
    }
  }
  RunWithEventHandlerOf(*target_frame, [&event](EventHandler& event_handler) {
    event_handler.SendContextMenuEvent(event,
                                       /*override_target_element=*/nullptr);
  });
}

Frame& FrameWidget::FindMouseEventTarget(const WebMouseEvent& event) {
  // Ignore mouse_capture_target_ if there are no mouse buttons currently down
  // because this is only for the purpose of dragging.
  if (mouse_capture_target_ &&
      (event.type == WebMouseEvent::Type::kMouseUp || event.HasButtonDown())) {
    return *mouse_capture_target_;
  }
  // No frame below the top is where the mouse is that left the window.
  return event.type == WebMouseEvent::Type::kMouseLeave
             ? *top_
             : FindLocalRootAt(*top_, event);
}

void FrameWidget::ReleaseMouseCaptureBefore(const WebMouseEvent& event,
                                            Frame& target) {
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
  Frame& local_root = FindLocalRootAt(*top_, event);
  if (&local_root != &target) {
    SendMouseEnterOrLeaveEvents(event, local_root,
                                WebInputEvent::kRelativeMotionEvent,
                                /*include_target=*/true);
  }
}

// static
void FrameWidget::SetHasPointerRawUpdateEventHandlers() {
  g_has_pointerrawupdate_handlers = true;
}

// static
bool FrameWidget::HasPointerRawUpdateEventHandlers() {
  return g_has_pointerrawupdate_handlers;
}

void FrameWidget::DispatchRawUpdates() {
  DispatchCoalesced(std::exchange(queued_raw_updates_, {}),
                    /*is_raw_update=*/true);
}

void FrameWidget::DispatchRafAlignedInput() {
  DispatchRawUpdates();
  // What script does may bring more, for the next frame.
  DispatchCoalesced(std::exchange(queued_moves_, {}), /*is_raw_update=*/false);
  if (queued_moves_.empty()) {
    for (base::OnceCallback<void(bool)>& done :
         std::exchange(when_dispatched_, {})) {
      std::move(done).Run(/*dispatched=*/true);
    }
  }
}

void FrameWidget::DispatchCoalesced(const std::vector<WebMouseEvent>& moves,
                                    bool is_raw_update) {
  size_t begin = 0;
  while (begin < moves.size()) {
    const base::WeakPtr<Frame> target =
        FindMouseEventTarget(moves[begin]).GetWeakPtr();
    if (!is_raw_update) {
      ReleaseMouseCaptureBefore(moves[begin], *target);
      if (target) {
        SendMouseEnterOrLeaveEvents(moves[begin], *target);
      }
    }
    size_t end = begin + 1;
    while (end < moves.size() && CanCoalesce(moves[end], moves[begin]) &&
           &FindMouseEventTarget(moves[end]) == target.get()) {
      ++end;
    }
    if (target) {
      DispatchMouseEvent(*target, moves[end - 1],
                         {moves.begin() + begin, moves.begin() + end},
                         is_raw_update);
    }
    begin = end;
  }
}

void FrameWidget::CallWhenMovesDispatched(
    base::OnceCallback<void(bool dispatched)> done) {
  if (queued_moves_.empty()) {
    std::move(done).Run(/*dispatched=*/true);
    return;
  }
  when_dispatched_.push_back(std::move(done));
}

Frame* FrameWidget::FrameUnderMouse() const {
  Frame* frame = last_mouse_move_target_.get();
  while (frame) {
    const Document* const document = event_handling_util::DocumentOf(*frame);
    const EventHandler* const event_handler =
        document ? document->ExistingEventHandler() : nullptr;
    Frame* const subframe =
        event_handler ? event_handler->LastMouseMoveEventSubframe() : nullptr;
    if (!subframe) {
      break;
    }
    frame = subframe;
  }
  return frame;
}

void FrameWidget::SendMouseEnterOrLeaveEvents(
    const WebMouseEvent& event,
    Frame& target,
    WebInputEvent::Modifiers extra_modifiers,
    bool include_target) {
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
  // Which frames get what, before script removes one.
  std::vector<std::pair<base::WeakPtr<Frame>, WebMouseEvent>> events;
  // Send MouseLeaves.
  for (Frame* const view : exited_views) {
    events.emplace_back(view->GetWeakPtr(), mouse_leave);
  }
  // The ancestor might need to trigger MouseOut handlers.
  if (common_ancestor && (include_target || common_ancestor != &target)) {
    events.emplace_back(common_ancestor->GetWeakPtr(), mouse_move);
  }
  // Send MouseMoves to trigger MouseEnter handlers.
  for (Frame* const view : entered_views) {
    if (view != &target || include_target) {
      events.emplace_back(view->GetWeakPtr(), mouse_move);
    }
  }
  for (const auto& [frame, frame_event] : events) {
    if (frame) {
      // A move to a frame around the target is one like any other, if the mouse
      // is what moved.
      std::vector<WebMouseEvent> coalesced_events;
      if (frame_event.type == WebMouseEvent::Type::kMouseMove) {
        coalesced_events.push_back(frame_event);
        if (g_has_pointerrawupdate_handlers) {
          DispatchMouseEvent(*frame, frame_event, coalesced_events,
                             /*is_raw_update=*/true);
        }
      }
      if (!frame) {
        continue;
      }
      DispatchMouseEvent(*frame, frame_event, coalesced_events);
    }
  }
}

void FrameWidget::RecomputeMouseHoverState() {
  std::vector<base::WeakPtr<Frame>> local_roots;
  AppendLocalRoots(*top_, local_roots);
  for (const base::WeakPtr<Frame>& local_root : local_roots) {
    const Document* const document =
        local_root ? event_handling_util::DocumentOf(*local_root) : nullptr;
    if (document && document->ExistingEventHandler()) {
      RunWithEventHandlerOf(*local_root, [](EventHandler& event_handler) {
        event_handler.RecomputeMouseHoverStateIfNeeded();
      });
    }
  }
}

void FrameWidget::DispatchMouseEvent(
    Frame& local_root,
    const WebMouseEvent& event,
    const std::vector<WebMouseEvent>& coalesced_events,
    bool is_raw_update) {
  RunWithEventHandlerOf(local_root, [&](EventHandler& event_handler) {
    if (is_raw_update) {
      event_handler.HandlePointerRawUpdate(event, coalesced_events);
    } else {
      event_handler.HandleQueuedMouseEvent(event, coalesced_events);
    }
  });
}

void FrameWidget::NotifyPresentationTime(PresentationCallback callback) {
  presentation_callbacks_.push_back(std::move(callback));
  RequestFrameForPresentation();
}

void FrameWidget::ScheduleVisualUpdate() {
  needs_visual_update_ = true;
  if (AwaitsPresentation()) {
    top_->GetPageAnimator().ScheduleAnimationIfNeeded();
  }
}

void FrameWidget::RequestFrameForPresentation() {
  if (!AwaitsPresentation()) {
    return;
  }
  top_->GetPageAnimator().ScheduleAnimationIfNeeded();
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

void FrameWidget::WillHandleInput() {
  if (!AwaitsPresentation()) {
    needs_visual_update_ = false;
    top_->GetPageAnimator().AssumeChangesShown();
  }
}

}  // namespace mitto
