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
#include "base/functional/function_ref.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/keyboard_event_manager.h"
#include "mitto/dom/page_animator.h"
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

// The frame in the document of `frame` that is at the place of the event, if
// there is one. No script asks for this hit test, which may lay the document
// out and start what its boxes load, so it enters the window's context itself.
Frame* FindSubframe(const Frame& frame, const WebMouseEvent& event) {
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
          *document, event.position_in_widget,
          HitTestRequest::kReadOnly | HitTestRequest::kMove));
}

// RenderWidgetTargeter's answer: the topmost frame of the process whose
// document is at the place of the event.
Frame& FindMouseEventTarget(Frame& top, const WebMouseEvent& event) {
  Frame* frame = &top;
  while (Frame* const subframe = FindSubframe(*frame, event)) {
    frame = subframe;
  }
  return LocalRootOf(*frame);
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

// Runs `run` with the event handler of the document of `local_root`, in the
// context of its window, if it has both.
void RunWithEventHandlerOf(const Frame& local_root,
                           base::FunctionRef<void(EventHandler&)> run) {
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
  run(document->EnsureEventHandler());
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
    if (g_has_pointerrawupdate_handlers) {
      queued_raw_updates_.push_back(event);
    }
    queued_moves_.push_back(event);
    // SetNeedsMainFrame().
    top_->GetPageAnimator().ScheduleAnimationIfNeeded();
    return;
  }
  // FindMouseEventTarget(): a leave of the window goes to the frame at its top,
  // once those that the mouse was in below it have theirs.
  DispatchRafAlignedInput();
  SendMouseEnterOrLeaveEvents(event, *top_);
  DispatchMouseEvent(*top_, event, /*coalesced_events=*/{});
}

// static
void FrameWidget::SetHasPointerRawUpdateEventHandlers() {
  g_has_pointerrawupdate_handlers = true;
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
  const bool has_remote_frames = HasRemoteFrames(*top_);
  size_t begin = 0;
  while (begin < moves.size()) {
    Frame& target =
        has_remote_frames ? FindMouseEventTarget(*top_, moves[begin]) : *top_;
    const base::WeakPtr<Frame> weak_target = target.GetWeakPtr();
    if (!is_raw_update) {
      SendMouseEnterOrLeaveEvents(moves[begin], target);
    }
    size_t end = begin + 1;
    while (end < moves.size() && CanCoalesce(moves[end], moves[begin]) &&
           (!has_remote_frames ||
            &FindMouseEventTarget(*top_, moves[end]) == weak_target.get())) {
      ++end;
    }
    if (weak_target) {
      DispatchMouseEvent(*weak_target, moves[end - 1],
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

void FrameWidget::SendMouseEnterOrLeaveEvents(const WebMouseEvent& event,
                                              Frame& target) {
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
  // Which frames get what, before script removes one.
  std::vector<std::pair<base::WeakPtr<Frame>, WebMouseEvent>> events;
  // Send MouseLeaves.
  for (Frame* const view : exited_views) {
    events.emplace_back(view->GetWeakPtr(), mouse_leave);
  }
  // The ancestor might need to trigger MouseOut handlers.
  if (common_ancestor && common_ancestor != &target) {
    events.emplace_back(common_ancestor->GetWeakPtr(), mouse_move);
  }
  // Send MouseMoves to trigger MouseEnter handlers.
  for (Frame* const view : entered_views) {
    if (view != &target) {
      events.emplace_back(view->GetWeakPtr(), mouse_move);
    }
  }
  for (const auto& [frame, frame_event] : events) {
    if (frame) {
      // A move to a frame around the target is one like any other.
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

}  // namespace mitto
