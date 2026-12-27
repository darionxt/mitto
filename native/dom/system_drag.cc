// Copyright 2012 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: content/browser/web_contents/web_contents_view_aura.cc
// Upstream: content/browser/web_contents/web_contents_view_drag_security_info.cc
// Upstream: ui/base/dragdrop/drag_source_win.cc
// Upstream: ui/views/widget/desktop_aura/desktop_drop_target_win.cc

#include "mitto/dom/system_drag.h"

#include <stdint.h>

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/time/time.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/machine_mouse.h"
#include "mitto/dom/mouse_event_geometry.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/window.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {
namespace {

// The timing of DoDragDrop(), as Chrome 157 was recorded with it: a place comes
// again with the display's next frame once the mouse has moved, and 50 to 75
// milliseconds after the last time while it rests.
constexpr base::TimeDelta kRestInterval = base::Microseconds(62500);

// What Windows tells of the keyboard and of the mouse in a drag.
constexpr uint32_t kKeys = WebInputEvent::kShiftKey |
                           WebInputEvent::kControlKey | WebInputEvent::kAltKey;
constexpr uint32_t kButtons = WebInputEvent::kLeftButtonDown |
                              WebInputEvent::kMiddleButtonDown |
                              WebInputEvent::kRightButtonDown;

// The three that Windows knows, for a page that allows "all".
constexpr DragOperationsMask kSystemOperations =
    kDragOperationCopy | kDragOperationLink | kDragOperationMove;

void StartTimer(base::OneShotTimer& timer,
                base::TimeDelta delay,
                base::OnceClosure task) {
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  timer.Stop();
  timer.SetTaskRunner(event_loop->TaskRunner(TaskType::kInternalDefault));
  timer.Start(FROM_HERE, delay, std::move(task));
}

}  // namespace

SystemDrag::SystemDrag(FrameWidget& widget) : widget_(widget) {}

SystemDrag::~SystemDrag() = default;

void SystemDrag::Start(Frame& source,
                       DropData data,
                       DragOperationsMask operations,
                       const WebMouseEvent& mouse) {
  CHECK(!IsActive());
  state_ = State::kStarting;
  source_ = event_handling_util::LocalRootOf(source).GetWeakPtr();
  source_process_ = source.DomWindow()->Process();
  data_ = std::move(data);
  operations_ = operations & kSystemOperations;
  mouse_ = mouse;
  StartTimer(start_timer_, base::TimeDelta(),
             base::BindOnce(&SystemDrag::Begin, base::Unretained(this)));
}

void SystemDrag::Cancel() {
  start_timer_.Stop();
  frame_timer_.Stop();
  rest_timer_.Stop();
  state_ = State::kNone;
  source_ = nullptr;
  target_ = nullptr;
  operation_ = DragOperation::kNone;
  data_ = DropData();
}

void SystemDrag::HandleMouseEvent(const WebMouseEvent& event) {
  mouse_ = event;
  if (state_ != State::kDragging) {
    return;
  }
  if (event.type == WebMouseEvent::Type::kMouseMove) {
    Update();
    if (state_ == State::kDragging && !frame_timer_.IsRunning()) {
      const base::TimeTicks now = base::TimeTicks::Now();
      const base::TimeDelta frame_interval =
          base::Hertz(widget_->top().DomWindow()->Start().refresh_rate);
      StartTimer(frame_timer_,
                 now.SnappedToNextTick(begin_time_, frame_interval) - now,
                 base::BindOnce(&SystemDrag::Update, base::Unretained(this)));
    }
    return;
  }
  // DragSourceWin::QueryContinueDrag().
  if (!(event.modifiers &
        (WebInputEvent::kLeftButtonDown | WebInputEvent::kRightButtonDown))) {
    Drop();
  }
}

void SystemDrag::HandleKeyboardEvent(const WebKeyboardEvent& event) {
  const uint32_t before = mouse_.modifiers;
  mouse_.modifiers = (before & ~kKeys) | (event.modifiers & kKeys);
  // A key that comes while the drag starts has gone to the page before
  // DoDragDrop() could see it.
  if (state_ != State::kDragging) {
    return;
  }
  if (event.type == WebKeyboardEvent::Type::kRawKeyDown &&
      event.windows_key_code == VKEY_ESCAPE) {
    Exit();
    End(DragOperation::kNone);
  } else if (mouse_.modifiers != before) {
    // DoDragDrop() calls IDropTarget::DragOver() for a change of the keys too,
    // and a drop does what the last call said.
    Update();
  }
}

void SystemDrag::Begin() {
  state_ = State::kDragging;
  begin_time_ = base::TimeTicks::Now();
  if ((mouse_.modifiers & WebInputEvent::kLeftButtonDown) && IsInViewport()) {
    Update();
  } else {
    End(DragOperation::kNone);
  }
  widget_->DidBeginSystemDrag();
}

void SystemDrag::Update() {
  if (!IsInViewport()) {
    Exit();
    return;
  }
  const Place place = CurrentPlace();
  // What a drop does stays as it was over a frame that must not hear of the
  // drag, and so does the frame that the mouse was in before.
  if (Frame* const target = FindTarget(place)) {
    if (target_.get() != target) {
      Enter(*target, place);
    }
    if (target_) {
      operation_ = widget_->DragTargetDragOver(
          *target_, place, operations_, mouse_.modifiers & (kKeys | kButtons));
    }
  }
  // The page may have closed its window.
  if (state_ == State::kDragging) {
    StartTimer(rest_timer_, kRestInterval,
               base::BindOnce(&SystemDrag::Update, base::Unretained(this)));
  }
}

void SystemDrag::Exit() {
  frame_timer_.Stop();
  rest_timer_.Stop();
  operation_ = DragOperation::kNone;
  if (Frame* const target = std::exchange(target_, nullptr).get()) {
    // CompleteDragExit() gives no place, whatever the frame.
    widget_->DragTargetDragLeave(*target, /*place=*/std::nullopt);
  }
}

void SystemDrag::Drop() {
  if (operation_ == DragOperation::kNone || !IsInViewport()) {
    Exit();
    End(DragOperation::kNone);
    return;
  }
  const DragOperation operation = operation_;
  const Place place = {.client = CurrentPlace().client,
                       .screen = CursorPlace().screen};
  if (Frame* const target = FindTarget(place)) {
    if (target_.get() != target) {
      Enter(*target, place);
    }
    if (target_) {
      widget_->DragTargetDrop(*target_, data_, place,
                              mouse_.modifiers & (kKeys | kButtons));
    }
  }
  End(operation);
}

void SystemDrag::End(DragOperation operation) {
  frame_timer_.Stop();
  rest_timer_.Stop();
  if (source_) {
    widget_->DragSourceEndedAt(*source_, CursorPlace(), operation);
  }
  widget_->DragSourceSystemDragEnded();
  Cancel();
}

Frame* SystemDrag::FindTarget(const Place& place) const {
  Frame& frame = widget_->FrameAt(place.client);
  // WebContentsViewDragSecurityInfo::IsValidDragTarget().
  if (!frame.DomWindow() ||
      !IsInSameProcess(frame.DomWindow()->Process(), *source_process_)) {
    return nullptr;
  }
  return &event_handling_util::LocalRootOf(frame);
}

void SystemDrag::Enter(Frame& target, const Place& place) {
  const base::WeakPtr<Frame> entered = target.GetWeakPtr();
  if (Frame* const left = std::exchange(target_, nullptr).get()) {
    widget_->DragTargetDragLeave(*left, place);
  }
  if (!entered || state_ != State::kDragging) {
    return;
  }
  target_ = entered;
  operation_ = widget_->DragTargetDragEnter(
      *entered, data_, {.client = place.client, .screen = CursorPlace().screen},
      operations_, mouse_.modifiers & (kKeys | kButtons));
}

SystemDrag::Place SystemDrag::CurrentPlace() const {
  const float scale = LayoutZoomFactor(widget_->top().DomWindow());
  const gfx::PointF place =
      gfx::ScalePoint(mouse_.position_in_widget, 1 / scale);
  const gfx::PointF pixel(gfx::ToFlooredPoint(place));
  return {.client = gfx::ScalePoint(pixel, scale),
          .screen = mouse_.position_in_screen + (pixel - place)};
}

SystemDrag::Place SystemDrag::CursorPlace() const {
  const float scale = LayoutZoomFactor(widget_->top().DomWindow());
  const gfx::PointF screen(gfx::ToFlooredPoint(mouse_.position_in_screen));
  // ScreenWin::ScreenToDIPRect() rounds the place of the window.
  const gfx::PointF origin(gfx::ToRoundedPoint(
      MachineMouse::Display::Of(widget_->top().DomWindow()->Start()).origin));
  return {.client = gfx::PointAtOffsetFromOrigin(
              gfx::ScaleVector2d(screen - origin, scale)),
          .screen = screen};
}

bool SystemDrag::IsInViewport() const {
  Window& window = *widget_->top().DomWindow();
  const gfx::PointF place = CurrentPlace().client;
  const float scale = LayoutZoomFactor(&window);
  return place.x() >= 0 && place.y() >= 0 &&
         place.x() < static_cast<float>(window.InnerWidth()) * scale &&
         place.y() < static_cast<float>(window.InnerHeight()) * scale;
}

}  // namespace mitto
