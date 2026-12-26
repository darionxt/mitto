// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#ifndef MITTO_LAYOUT_COMPOSITOR_SCROLL_H_
#define MITTO_LAYOUT_COMPOSITOR_SCROLL_H_

// The scroll of one box by the mouse's wheel, which Chrome's compositor runs
// on its own: cc's ScrollOffsetAnimationsImpl and the part of its InputHandler
// that moves the scroller that a sequence of wheel events has latched to. The
// main thread hears of it as a frame begins, and does not start it.
//
// Upstream: cc/animation/scroll_offset_animations_impl.cc
// Upstream: cc/input/input_handler.cc
// Upstream: cc/trees/layer_tree_host_impl.cc

#include <optional>

#include "base/time/time.h"
#include "mitto/layout/scroll_offset_animation_curve.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CompositorScroll final
    : public cppgc::GarbageCollected<CompositorScroll> {
 public:
  explicit CompositorScroll(ScrollableArea& scrollable_area);
  CompositorScroll(const CompositorScroll&) = delete;
  CompositorScroll& operator=(const CompositorScroll&) = delete;
  ~CompositorScroll();

  void Trace(cppgc::Visitor* visitor) const;

  // InputHandler::ComputeScrollDelta(): how much of `delta` the box takes from
  // where it is, which is no more than its own size.
  gfx::Vector2dF ComputeScrollDelta(const gfx::Vector2dF& delta) const;

  // A sequence of wheel events has latched to the box.
  void Begin() { is_latched_ = true; }
  // InputHandler::ScrollLatchedScroller(): scrolls by `delta`, smoothly unless
  // the delta is a precise one. Returns whether that moves the box.
  bool Update(const gfx::Vector2dF& delta,
              bool is_precise,
              const ScrollableArea::CompositorFrame& frame,
              base::TimeDelta delayed_by);
  // InputHandler::ScrollEnd(): the sequence is over. The page hears of that
  // once the box is where it goes to.
  void End();

  // Whether the scroll still runs, which a new sequence then goes on with.
  bool IsAnimating() const { return animation_curve_.has_value(); }
  // Whether a sequence has the box, or its scroll still runs.
  bool IsScrolling() const { return is_latched_ || IsAnimating(); }
  // Whether a frame has something to do here.
  bool NeedsFrames() const {
    return IsAnimating() || moved_to_ || is_scroll_end_due_;
  }

  // AdjustImplOnlyScrollOffsetAnimation(): the main thread has moved the box by
  // `adjustment` meanwhile.
  void AdjustAnimation(const gfx::Vector2d& adjustment);

  // LayerTreeHost::ApplyCompositorChanges(), as a frame begins.
  void ApplyCompositorUpdate(base::TimeTicks frame_time);
  // LayerTreeHostImpl::UpdateAnimationState(), once the frame is drawn.
  void UpdateAnimationState();

 private:
  // The delta along the axes that the user can scroll.
  gfx::Vector2dF UserScrollableDelta(const gfx::Vector2dF& delta) const;
  // Where the compositor has the box.
  ScrollOffset CurrentOffset() const;
  // How far into the animation it is as a frame of `frame_time` ticks.
  base::TimeDelta LocalTime(base::TimeTicks frame_time) const;
  // Asks for frames, without which the box is where it goes to at once.
  void RequestFrames();
  void DidEnd();

  const cppgc::Member<ScrollableArea> scrollable_area_;
  std::optional<ScrollOffsetAnimationCurve> animation_curve_;
  // Nothing until the first frame of the animation.
  std::optional<base::TimeTicks> start_time_;
  // KeyframeModel::hold_time(): how far into it that frame is.
  base::TimeDelta hold_time_;
  // The last frame has shown its end.
  bool is_finished_ = false;
  // Where the compositor has moved the box to at once, which the main thread
  // has yet to hear of.
  std::optional<ScrollOffset> moved_to_;
  bool is_latched_ = false;
  // Whether the sequence has moved the box so far.
  bool did_scroll_ = false;
  // The next frame tells the page of the scroll's end.
  bool is_scroll_end_due_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_COMPOSITOR_SCROLL_H_
