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
#include "base/location.h"
#include "base/time/time.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/keyboard_event_manager.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {
namespace {

// LocalFrame::LocalFrameRoot(): the topmost of the frames around `frame` that
// are all in its process.
Frame& LocalRootOf(Frame& frame) {
  Frame* root = &frame;
  while (Frame* const parent = root->Parent()) {
    const Window* const window = root->DomWindow();
    const Window* const parent_window = parent->DomWindow();
    if (window && parent_window &&
        !IsInSameProcess(window->Process(), parent_window->Process())) {
      break;
    }
    root = parent;
  }
  return *root;
}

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

// The frame in the document of `frame` that is at `position`, if there is one.
// No script asks for this hit test, which may lay the document out and start
// what its boxes load, so it enters the window's context itself.
Frame* FindSubframe(const Frame& frame, const gfx::PointF& position) {
  Document* const document = event_handling_util::DocumentOf(frame);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!document ||
      !ExecutionContext::V8ContextOf(isolate, document->DefaultView())
           .ToLocal(&context)) {
    return nullptr;
  }
  const v8::Context::Scope context_scope(context);
  return event_handling_util::GetTargetSubframe(
      event_handling_util::PerformMouseEventHitTest(
          *document, position,
          HitTestRequest::kReadOnly | HitTestRequest::kMove));
}

// The innermost of `top` and the frames under it whose document is at
// `position`.
Frame& FindFrameAt(Frame& top, const gfx::PointF& position) {
  Frame* frame = &top;
  while (frame->ChildCount() > 0) {
    Frame* const subframe = FindSubframe(*frame, position);
    if (!subframe) {
      break;
    }
    frame = subframe;
  }
  return *frame;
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

// WebMouseEvent::CanCoalesce(): whether a later event of the same frame may
// join `event`.
bool CanCoalesce(const WebMouseEvent& event, const WebMouseEvent& later) {
  return event.type == WebMouseEvent::Type::kMouseMove &&
         event.type == later.type && event.modifiers == later.modifiers;
}

// How long moves wait for a frame at most.
constexpr base::TimeDelta kMaxRafDelay = base::Seconds(5);

}  // namespace

// An event on its way from the browser process.
struct FrameWidget::RoutedEvent {
  // The topmost frame of the process that gets it.
  base::WeakPtr<Frame> local_root;
  WebMouseEvent event;
};

FrameWidget::FrameWidget(Frame& top) : top_(top) {}

FrameWidget::~FrameWidget() {
  for (base::OnceCallback<void(bool)>& done : when_dispatched_) {
    std::move(done).Run(/*dispatched=*/false);
  }
}

WebInputEventResult FrameWidget::HandleKeyboardEvent(
    const WebKeyboardEvent& event) {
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

void FrameWidget::HandleMouseEvent(const WebMouseEvent& event) {
  if (event.type == WebMouseEvent::Type::kMouseMove) {
    queued_moves_.push_back(event);
    SetNeedsMainFrame();
    return;
  }
  // FindMouseEventTarget(): a leave of the window goes to the frame at its top,
  // once those that the mouse was in below it have theirs.
  DispatchRafAlignedInput();
  std::vector<RoutedEvent> events;
  RouteMouseEvent(event, *top_, events);
  DispatchRoutedEvents(events);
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

void FrameWidget::DispatchRafAlignedInput() {
  raf_fallback_timer_.Stop();
  if (!queued_moves_.empty()) {
    // What script does may bring more, for the next frame.
    const std::vector<WebMouseEvent> moves = std::exchange(queued_moves_, {});
    const bool has_remote_frames = HasRemoteFrames(*top_);
    std::vector<RoutedEvent> events;
    for (const WebMouseEvent& move : moves) {
      // RenderWidgetTargeter's answer.
      Frame& target = has_remote_frames
                          ? LocalRootOf(FrameAt(move.position_in_widget))
                          : *top_;
      RouteMouseEvent(move, target, events);
    }
    DispatchRoutedEvents(events);
  }
  if (queued_moves_.empty()) {
    for (base::OnceCallback<void(bool)>& done :
         std::exchange(when_dispatched_, {})) {
      std::move(done).Run(/*dispatched=*/true);
    }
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

Frame& FrameWidget::FrameAt(const gfx::PointF& position) const {
  return FindFrameAt(*top_, position);
}

void FrameWidget::RouteMouseEvent(const WebMouseEvent& event,
                                  Frame& target,
                                  std::vector<RoutedEvent>& events) {
  SendMouseEnterOrLeaveEvents(event, target, events);
  events.push_back({target.GetWeakPtr(), event});
}

void FrameWidget::SendMouseEnterOrLeaveEvents(
    const WebMouseEvent& event,
    Frame& target,
    std::vector<RoutedEvent>& events) {
  // Without one, as the frame that had the mouse is gone, every frame from the
  // top down is entered, where the browser process goes on from its parent.
  Frame* const last_target = last_mouse_move_target_
                                 ? &LocalRootOf(*last_mouse_move_target_)
                                 : nullptr;
  last_mouse_move_target_ = target.GetWeakPtr();
  if (last_target == &target) {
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
  mouse_leave.type = WebMouseEvent::Type::kMouseLeave;
  WebMouseEvent mouse_move = event;
  mouse_move.type = WebMouseEvent::Type::kMouseMove;
  // Send MouseLeaves.
  for (Frame* const view : exited_views) {
    events.push_back({view->GetWeakPtr(), mouse_leave});
  }
  // The ancestor might need to trigger MouseOut handlers.
  if (common_ancestor && common_ancestor != &target) {
    events.push_back({common_ancestor->GetWeakPtr(), mouse_move});
  }
  // Send MouseMoves to trigger MouseEnter handlers.
  for (Frame* const view : entered_views) {
    if (view != &target) {
      events.push_back({view->GetWeakPtr(), mouse_move});
    }
  }
}

void FrameWidget::DispatchRoutedEvents(const std::vector<RoutedEvent>& events) {
  std::vector<bool> has_joined(events.size());
  for (size_t i = 0; i < events.size(); ++i) {
    const auto& [local_root, event] = events[i];
    if (has_joined[i] || !local_root) {
      continue;
    }
    if (event.type != WebMouseEvent::Type::kMouseMove) {
      DispatchMouseEvent(*local_root, event, /*coalesced_events=*/{});
      continue;
    }
    std::vector<WebMouseEvent> coalesced_events = {event};
    for (size_t next = i + 1; next < events.size(); ++next) {
      if (events[next].local_root.get() != local_root.get()) {
        continue;
      }
      if (!CanCoalesce(event, events[next].event)) {
        break;
      }
      coalesced_events.push_back(events[next].event);
      has_joined[next] = true;
    }
    DispatchMouseEvent(*local_root, coalesced_events.back(), coalesced_events);
  }
}

void FrameWidget::DispatchMouseEvent(
    Frame& local_root,
    const WebMouseEvent& event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  Document* const document = event_handling_util::DocumentOf(local_root);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!document ||
      !ExecutionContext::V8ContextOf(isolate, document->DefaultView())
           .ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  document->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(event,
                                                             coalesced_events);
}

}  // namespace mitto
