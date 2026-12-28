// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/wheel_scroller.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "mitto/layout/compositor_scroll.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {
namespace {

using event_handling_util::DocumentOf;
using event_handling_util::LocalRootOf;
using event_handling_util::PerformMouseEventHitTest;
using event_handling_util::PositionIn;
using event_handling_util::RunInContextOf;

// kDefaultMouseWheelLatchingTransaction and kWheelLatchingSlopRegion, in CSS
// pixels.
constexpr base::TimeDelta kLatchingTransaction = base::Milliseconds(500);
constexpr double kWheelLatchingSlopRegion = 10.0;

// Whether two deltas along one axis go the same way.
bool IsConsistent(float delta, float first_delta) {
  return (delta == 0 && first_delta == 0) || delta * first_delta > 0;
}

// LayoutObject::InsideBlockingWheelEventHandler(), of the box of `node`.
bool IsInsideBlockingHandler(const Node& node) {
  for (const Node* ancestor = &node; ancestor;
       ancestor = FlatTreeTraversal::Parent(*ancestor)) {
    const ShadowRoot* const shadow_root =
        ancestor->IsElementNode()
            ? static_cast<const Element*>(ancestor)->GetShadowRoot()
            : nullptr;
    if (ancestor->HasBlockingWheelListeners() ||
        (shadow_root && shadow_root->HasBlockingWheelListeners())) {
      return true;
    }
  }
  return false;
}

// The same for all boxes at `place`, whatever covers them, in `frame` and those
// under it that are in its process.
bool HasBlockingHandlerIn(const Frame& frame, const gfx::PointF& place) {
  bool found = false;
  RunInContextOf(frame, [&](Document& document) {
    const Window* const window = document.DefaultView();
    if (document.HasBlockingWheelListeners() ||
        (window && window->HasBlockingWheelListeners())) {
      found = true;
      return;
    }
    const HitTestResult result = PerformMouseEventHitTest(
        document, place,
        HitTestRequest::kReadOnly | HitTestRequest::kListBased |
            HitTestRequest::kPenetratingList);
    for (const Node* const node : result.ListBasedTestResult()) {
      Frame* const subframe = event_handling_util::SubframeForTargetNode(node);
      if (IsInsideBlockingHandler(*node) ||
          (subframe && &LocalRootOf(*subframe) != subframe &&
           HasBlockingHandlerIn(*subframe, place))) {
        found = true;
        return;
      }
    }
  });
  return found;
}

// The area that scrolls the content of `box`, or null.
ScrollableArea* ScrollableAreaOf(LayoutBox& box) {
  Node* const node = box.GetNode();
  if (!node) {
    return nullptr;
  }
  LayoutBox* const scrolling_box =
      node->IsElementNode()
          ? static_cast<Element*>(node)->GetLayoutBoxForScrolling()
          : &box;
  return scrolling_box && scrolling_box->IsScrollContainer()
             ? &scrolling_box->EnsureScrollableArea()
             : nullptr;
}

}  // namespace

WheelScroller::WheelScroller(Frame& top, Send send)
    : top_(top), send_(std::move(send)) {}

WheelScroller::~WheelScroller() = default;

bool WheelScroller::WouldJoin(const WebMouseWheelEvent& last,
                              WebMouseWheelEvent event) const {
  // While the page has yet to answer, MouseWheelEventQueue holds the event.
  if (event.is_precise || event_sent_ || !sequence_ ||
      !sequence_->GoesOnWith(event) || document_.Get() != DocumentOf(*top_)) {
    return false;
  }
  event.phase = WebMouseWheelEvent::Phase::kChanged;
  return last.CanCoalesce(event);
}

void WheelScroller::HandleWheelEvent(WebMouseWheelEvent event) {
  if (Document* const document = DocumentOf(*top_);
      document_.Get() != document) {
    Reset();
    document_ = document;
  }

  if (event.is_precise) {
    // InputInjector::InjectWheelEvent(), which goes around the phase handler:
    // an event is a sequence of its own.
    event.phase = WebMouseWheelEvent::Phase::kBegan;
    QueueEvent(event);
    event.delta_x = 0;
    event.delta_y = 0;
    event.wheel_ticks_x = 0;
    event.wheel_ticks_y = 0;
    event.phase = WebMouseWheelEvent::Phase::kEnded;
    event.is_blocking = false;
    QueueEvent(event);
    return;
  }

  // MouseWheelPhaseHandler::AddPhaseIfNeededAndScheduleEndEvent(). The main
  // thread may be late for the timer.
  if (sequence_ && !sequence_->GoesOnWith(event)) {
    EndSequence();
  }
  if (sequence_) {
    event.phase = WebMouseWheelEvent::Phase::kChanged;
    sequence_->last = event;
  } else {
    event.phase = WebMouseWheelEvent::Phase::kBegan;
    sequence_ = {.first = event, .last = event};
  }
  end_timer_.Stop();
  end_timer_.SetTaskRunner(
      EventLoop::Get()->TaskRunner(TaskType::kUserInteraction));
  end_timer_.Start(
      FROM_HERE, kLatchingTransaction,
      base::BindOnce(&WheelScroller::EndSequence, base::Unretained(this)));
  QueueEvent(event);
}

bool WheelScroller::Sequence::GoesOnWith(
    const WebMouseWheelEvent& event) const {
  return event.time_stamp - last.time_stamp < kLatchingTransaction &&
         !BreaksAt(event);
}

bool WheelScroller::Sequence::BreaksAt(const WebMouseWheelEvent& event) const {
  // Break the latching when the location difference between the current and the
  // initial wheel event positions exceeds the maximum allowed threshold or when
  // the event modifiers have changed.
  if ((event.position_in_screen - first.position_in_screen).LengthSquared() >=
          kWheelLatchingSlopRegion * kWheelLatchingSlopRegion ||
      event.modifiers != first.modifiers) {
    return true;
  }
  // ShouldBreakLatchingDueToDirectionChange().
  return first_update == FirstUpdate::kNotConsumed &&
         (!IsConsistent(event.delta_x, first.delta_x) ||
          !IsConsistent(event.delta_y, first.delta_y));
}

void WheelScroller::EndSequence() {
  end_timer_.Stop();
  // SendSyntheticWheelEventWithPhaseEnded().
  WebMouseWheelEvent event = sequence_->last;
  sequence_.reset();
  event.time_stamp = base::TimeTicks::Now();
  event.delta_x = 0;
  event.delta_y = 0;
  event.wheel_ticks_x = 0;
  event.wheel_ticks_y = 0;
  event.phase = WebMouseWheelEvent::Phase::kEnded;
  event.is_blocking = false;
  QueueEvent(event);
}

void WheelScroller::Reset() {
  end_timer_.Stop();
  sequence_.reset();
  queue_.clear();
  event_sent_.reset();
  send_events_async_ = false;
  target_ = nullptr;
  is_scrolling_ = false;
  waiting_update_.reset();
  latched_area_ = nullptr;
}

void WheelScroller::QueueEvent(const WebMouseWheelEvent& event) {
  if (event_sent_ && !queue_.empty() && queue_.back().CanCoalesce(event)) {
    queue_.back().Coalesce(event);
    return;
  }
  queue_.push_back(event);
  TryForwardNextEvent();
}

void WheelScroller::TryForwardNextEvent() {
  while (!event_sent_ && !queue_.empty()) {
    event_sent_ = queue_.front();
    queue_.pop_front();
    if (event_sent_->phase == WebMouseWheelEvent::Phase::kBegan) {
      send_events_async_ = false;
      target_ = event_handling_util::FindLocalRootAt(
                    *top_, event_sent_->position_in_widget)
                    .GetWeakPtr();
    } else if (send_events_async_) {
      event_sent_->is_blocking = false;
    }
    // InputHandlerProxy::HandleMouseWheel(). Where no listener can cancel the
    // event, the page has it without an answer, or, as no one could tell, not
    // at all where it has no listener.
    if (event_sent_->is_blocking) {
      is_target_blocking_ =
          HasBlockingHandlerAt(event_sent_->position_in_widget);
    }
    if (!is_target_blocking_) {
      event_sent_->is_blocking = false;
    }
    send_.Run(*event_sent_, target_);
    if (!event_sent_->is_blocking) {
      ProcessAnswer(/*consumed=*/false);
    }
  }
}

void WheelScroller::DidHandleBlockingEvent(bool consumed) {
  // None waits any more if the window shows another document.
  if (event_sent_) {
    ProcessAnswer(consumed);
    TryForwardNextEvent();
  }
}

void WheelScroller::ProcessAnswer(bool consumed) {
  // MouseWheelEventQueue::ProcessMouseWheelAck().
  const WebMouseWheelEvent event = *event_sent_;
  event_sent_.reset();
  if (consumed || event.IsPageZoom()) {
    return;
  }
  // If event wasn't consumed then generate a gesture scroll for it. Swap X & Y
  // if Shift is down and when there is no horizontal movement.
  const Update update = {
      .delta = event.ScrollsSideways()
                   ? gfx::Vector2dF(-event.delta_y, 0)
                   : gfx::Vector2dF(-event.delta_x, -event.delta_y),
      .time_stamp = event.time_stamp,
      .is_precise = event.is_precise};
  if (!update.delta.IsZero()) {
    if (event.phase == WebMouseWheelEvent::Phase::kBegan) {
      send_events_async_ = true;
    }
    // It is possible that the wheel event with phaseBegan is consumed and no
    // scroll has begun.
    if (!is_scrolling_) {
      BeginScroll(event, update);
    }
    QueueUpdate(update);
  }
  if (event.phase == WebMouseWheelEvent::Phase::kEnded && is_scrolling_) {
    EndScroll();
  }
}

bool WheelScroller::HasBlockingHandlerAt(const gfx::PointF& place) const {
  return target_ && HasBlockingHandlerIn(*target_, PositionIn(*target_, place));
}

void WheelScroller::BeginFrame(base::TimeTicks frame_time) {
  last_frame_time_ = frame_time;
  ApplyWaitingUpdate();
}

void WheelScroller::BeginScroll(const WebMouseWheelEvent& event,
                                const Update& update) {
  is_scrolling_ = true;
  has_seen_first_update_ = false;
  // We may not have let go of the last area yet, if the scroll ended but still
  // runs. Then go on with the same one.
  ScrollableArea* area = LatchedArea();
  if (!area || !area->EnsureCompositorScroll().KeepsLatch()) {
    area = FindAreaToLatch(event.position_in_widget, update.delta);
    latched_area_ = area;
  }
  if (area) {
    area->EnsureCompositorScroll().Begin();
  }
}

void WheelScroller::QueueUpdate(const Update& update) {
  // The first one of a scroll goes out at once.
  if (!has_seen_first_update_) {
    has_seen_first_update_ = true;
    const bool consumed = ApplyUpdate(update);
    // MouseWheelPhaseHandler::GestureEventAck().
    if (sequence_ &&
        sequence_->first_update == Sequence::FirstUpdate::kNotArrived) {
      sequence_->first_update = consumed ? Sequence::FirstUpdate::kConsumed
                                         : Sequence::FirstUpdate::kNotConsumed;
    }
    return;
  }
  if (waiting_update_) {
    // CoalesceWith(), of which the newer time stamp stays.
    waiting_update_->delta += update.delta;
    waiting_update_->time_stamp = update.time_stamp;
  } else {
    waiting_update_ = update;
  }
  // SetNeedsAnimateInput().
  top_->GetPageAnimator().ScheduleAnimationIfNeeded();
}

bool WheelScroller::ApplyUpdate(const Update& update) {
  ScrollableArea* const area = LatchedArea();
  const Window* const window = top_->DomWindow();
  if (!area || !window) {
    return false;
  }
  const base::TimeTicks now = base::TimeTicks::Now();
  return area->EnsureCompositorScroll().Update(
      update.delta, update.is_precise,
      {.time = last_frame_time_.is_null() ? now : last_frame_time_,
       .interval = base::Hertz(window->Start().refresh_rate)},
      now - update.time_stamp);
}

void WheelScroller::ApplyWaitingUpdate() {
  if (waiting_update_) {
    ApplyUpdate(*std::exchange(waiting_update_, std::nullopt));
  }
}

void WheelScroller::EndScroll() {
  ApplyWaitingUpdate();
  is_scrolling_ = false;
  if (ScrollableArea* const area = LatchedArea()) {
    area->EnsureCompositorScroll().End();
  }
}

ScrollableArea* WheelScroller::LatchedArea() const {
  ScrollableArea* const area = latched_area_.Get();
  return area && area->GetLayoutBox() ? area : nullptr;
}

ScrollableArea* WheelScroller::FindAreaToLatch(
    const gfx::PointF& place,
    const gfx::Vector2dF& delta) const {
  // HitTestScrollNode(), in a frame of another process too, whose compositor
  // hands on to that of the frame around it what nothing there scrolls by.
  Frame* frame = &*top_;
  const Node* node = nullptr;
  while (true) {
    const gfx::PointF place_in_root_frame =
        PositionIn(LocalRootOf(*frame), place);
    Frame* subframe = nullptr;
    node = nullptr;
    RunInContextOf(*frame, [&](Document& document) {
      const HitTestResult result = PerformMouseEventHitTest(
          document, place_in_root_frame, HitTestRequest::kReadOnly);
      node = result.InnerNode();
      subframe = event_handling_util::GetTargetSubframe(result);
    });
    if (!subframe) {
      break;
    }
    frame = subframe;
  }

  while (true) {
    const Document* const document = DocumentOf(*frame);
    const LayoutObject* object = node ? node->GetLayoutObject() : nullptr;
    if (!object && document) {
      object = document->GetLayoutView();
    }
    for (LayoutBox* box = object ? object->EnclosingBox() : nullptr; box;
         box = box->ContainingBlock()) {
      ScrollableArea* const area = ScrollableAreaOf(*box);
      // Don't chain scrolls past the viewport.
      if (area &&
          ((!frame->Parent() && document && document->GetLayoutView() == box) ||
           area->LatchesTo(delta))) {
        return area;
      }
    }
    node = frame->Owner();
    if (!frame->Parent()) {
      return nullptr;
    }
    frame = frame->Parent();
  }
}

}  // namespace mitto
