// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#ifndef MITTO_DOM_WHEEL_SCROLLER_H_
#define MITTO_DOM_WHEEL_SCROLLER_H_

// What Chrome does with the mouse's wheel around the page's own events: its
// browser process makes a sequence of the turns and waits for the page's answer
// where a listener may give one, and its compositor scrolls what is under the
// mouse. Those are other processes and threads than the page's script; here it
// all runs between the tasks of the main thread, which can't tell.
//
// Upstream: content/browser/devtools/protocol/input_handler.cc
// Upstream: content/browser/renderer_host/input/mouse_wheel_phase_handler.cc
// Upstream: components/input/mouse_wheel_event_queue.cc
// Upstream: third_party/blink/renderer/platform/widget/input/input_handler_proxy.cc
// Upstream: cc/input/input_handler.cc

#include <deque>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class Document;
class Frame;
class ScrollableArea;

class WheelScroller {
 public:
  // Hands an event to the main thread, for `target`, the topmost frame of a
  // process. The page has it in the next frame.
  using Send = base::RepeatingCallback<void(const WebMouseWheelEvent& event,
                                            base::WeakPtr<Frame> target)>;

  // The scroller of the window whose top-level frame is `top`.
  WheelScroller(Frame& top, Send send);
  WheelScroller(const WheelScroller&) = delete;
  WheelScroller& operator=(const WheelScroller&) = delete;
  ~WheelScroller();

  // The wheel has turned. The event has no phase yet.
  void HandleWheelEvent(WebMouseWheelEvent event);
  // Whether the page would get `event`, if it came now, as one with `last`, the
  // last event that Send took and that waits for its frame.
  bool WouldJoin(const WebMouseWheelEvent& last,
                 WebMouseWheelEvent event) const;
  // The page has had the last event that Send took and that can be canceled.
  void DidHandleBlockingEvent(bool consumed);
  // Whether events wait for that answer.
  bool HasQueuedEvents() const { return !queue_.empty(); }

  // DeliverInputForBeginFrame(): a frame of the compositor begins.
  void BeginFrame(base::TimeTicks frame_time);
  bool NeedsFrame() const { return waiting_update_.has_value(); }

  // Forgets what belongs to the document that the window showed until now.
  void Reset();

 private:
  // The part of the scroll that an event asks for.
  struct Update {
    // Positive to the right and down, in the pixels of the display.
    gfx::Vector2dF delta;
    base::TimeTicks time_stamp;
    bool is_precise = false;
  };
  // MouseWheelPhaseHandler's: the events up to half a second apart that scroll
  // the same thing.
  struct Sequence {
    // FirstScrollUpdateAckState.
    enum class FirstUpdate { kNotArrived, kConsumed, kNotConsumed };

    // Whether `event` is of it too.
    bool GoesOnWith(const WebMouseWheelEvent& event) const;
    bool BreaksAt(const WebMouseWheelEvent& event) const;

    WebMouseWheelEvent first;
    WebMouseWheelEvent last;
    FirstUpdate first_update = FirstUpdate::kNotArrived;
  };

  void EndSequence();

  void QueueEvent(const WebMouseWheelEvent& event);
  void TryForwardNextEvent();
  void ProcessAnswer(bool consumed);
  // HasBlockingWheelEventHandlerAt(): whether a listener that can cancel the
  // event is on something at `place` of the window's viewport.
  bool HasBlockingHandlerAt(const gfx::PointF& place) const;

  void BeginScroll(const WebMouseWheelEvent& event, const Update& update);
  void QueueUpdate(const Update& update);
  // Returns whether anything scrolls by it.
  bool ApplyUpdate(const Update& update);
  void ApplyWaitingUpdate();
  void EndScroll();
  // The one that the events scroll, or null.
  ScrollableArea* LatchedArea() const;
  // FindNodeToLatch(): the innermost area at `place` that scrolls by `delta`,
  // or keeps the scroll to itself, or else the top-level frame's viewport.
  ScrollableArea* FindAreaToLatch(const gfx::PointF& place,
                                  const gfx::Vector2dF& delta) const;

  const raw_ref<Frame> top_;
  const Send send_;
  cppgc::WeakPersistent<Document> document_;

  std::optional<Sequence> sequence_;
  base::OneShotTimer end_timer_;

  // The events that wait for the answer to event_sent_.
  std::deque<WebMouseWheelEvent> queue_;
  std::optional<WebMouseWheelEvent> event_sent_;
  // Whether the page has let an event of the sequence pass, and can cancel none
  // of the others.
  bool send_events_async_ = false;
  // The topmost frame of the process that gets the events of the sequence, and
  // whether a listener there may cancel them.
  base::WeakPtr<Frame> target_;
  bool is_target_blocking_ = false;

  bool is_scrolling_ = false;
  bool has_seen_first_update_ = false;
  // What the next frame of the compositor scrolls by.
  std::optional<Update> waiting_update_;
  cppgc::WeakPersistent<ScrollableArea> latched_area_;
  base::TimeTicks last_frame_time_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WHEEL_SCROLLER_H_
