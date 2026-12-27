// Copyright 2012 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A drag of the mouse, once a page has begun one, for as long as Windows and
// Chrome's browser process have the mouse: DoDragDrop()'s loop, which goes by
// the buttons, Escape and the place of the mouse, and the view of the window,
// which tells the frame under it. The page's own part begins and ends at
// FrameWidget. Another window of the Page is as good as another application:
// the drag is outside there.
//
// Upstream: content/browser/web_contents/web_contents_view_aura.cc
// Upstream: content/browser/web_contents/web_contents_view_drag_security_info.cc
// Upstream: ui/base/dragdrop/drag_source_win.cc
// Upstream: ui/views/widget/desktop_aura/desktop_drop_target_win.cc

#ifndef MITTO_DOM_SYSTEM_DRAG_H_
#define MITTO_DOM_SYSTEM_DRAG_H_

#include <optional>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/drop_data.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/web_mouse_event.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

class Frame;
class FrameWidget;
struct WebKeyboardEvent;

class SystemDrag {
 public:
  // Where an event of a drag is.
  struct Place {
    // In the window's viewport, in the pixels of the display.
    gfx::PointF client;
    // On the screen, in CSS pixels.
    gfx::PointF screen;
  };

  // Of the window that `widget`, which holds this, is of.
  explicit SystemDrag(FrameWidget& widget);
  SystemDrag(const SystemDrag&) = delete;
  SystemDrag& operator=(const SystemDrag&) = delete;
  ~SystemDrag();

  // StartDragging(): the document of `source` drags `data`, for which it allows
  // `operations`. The browser process begins the drag in a task of its own,
  // behind the input that has already come, where the mouse then is, which was
  // last at `mouse`.
  void Start(Frame& source,
             DropData data,
             DragOperationsMask operations,
             const WebMouseEvent& mouse);
  // The window closes, and nobody hears of the drag any more.
  void Cancel();

  // Whether the page gets no input, as the drag has it.
  bool IsActive() const { return state_ != State::kNone; }
  // Whether the drag still has to begin.
  bool IsStarting() const { return state_ == State::kStarting; }

  void HandleMouseEvent(const WebMouseEvent& event);
  // Escape ends the drag, and any other key only changes the modifiers.
  void HandleKeyboardEvent(const WebKeyboardEvent& event);

 private:
  enum class State { kNone, kStarting, kDragging };

  void Begin();
  // OnDragUpdated(): the mouse has moved, or Windows says again where it is.
  void Update();
  // OnDragExited(): the mouse has left the page.
  void Exit();
  // OnDrop().
  void Drop();
  // EndDrag(), with what the target made of the drag.
  void End(DragOperation operation);

  // The topmost frame, of its process, of the one that is at `place`, unless a
  // drag from the source must not go there, or null.
  Frame* FindTarget(const Place& place) const;
  // Tells `target` that the drag comes, and the one before it that it goes.
  void Enter(Frame& target, const Place& place);

  // The mouse where a drag goes on: a whole CSS pixel of the viewport.
  Place CurrentPlace() const;
  // GetCursorScreenPoint(): the mouse at a whole CSS pixel of the screen, and
  // of the viewport, whose corner Chrome takes to be at one too.
  Place CursorPlace() const;
  bool IsInViewport() const;

  const raw_ref<FrameWidget> widget_;
  State state_ = State::kNone;
  // The topmost frame, of its process, of the one that the drag began in, and
  // that process.
  base::WeakPtr<Frame> source_;
  std::optional<RendererProcess> source_process_;
  DropData data_;
  DragOperationsMask operations_ = kDragOperationNone;
  // The last event of the mouse, with the modifiers of the keys since.
  WebMouseEvent mouse_;
  // Blink's current_rwh_for_drag_: the topmost frame of its process that the
  // mouse is in, and what a drop there would do.
  base::WeakPtr<Frame> target_;
  DragOperation operation_ = DragOperation::kNone;
  base::TimeTicks begin_time_;
  base::OneShotTimer start_timer_;
  // Windows tells the place again: with the next frame of the display after a
  // move, and once in a while.
  base::OneShotTimer frame_timer_;
  base::OneShotTimer rest_timer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SYSTEM_DRAG_H_
