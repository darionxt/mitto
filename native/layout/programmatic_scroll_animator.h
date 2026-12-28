// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A smooth scroll that a script asked for, of one scrollable area.
//
// Chrome runs it on its compositor where that scrolls the box without the main
// thread, and on the main thread otherwise, and a script can tell the two
// apart: the compositor's starts with the frame that hands it over and moves
// the box before a frame's `scroll` events, and the main thread's starts a
// frame later and moves it after them. A Page has no compositor, so the
// animator keeps the clock of its scroll too.
//
// Upstream: third_party/blink/renderer/core/scroll/programmatic_scroll_animator.cc
// Upstream: third_party/blink/renderer/core/scroll/programmatic_scroll_animator.h
// Upstream: third_party/blink/renderer/core/scroll/scroll_animator_compositor_coordinator.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_animator_compositor_coordinator.h

#ifndef MITTO_LAYOUT_PROGRAMMATIC_SCROLL_ANIMATOR_H_
#define MITTO_LAYOUT_PROGRAMMATIC_SCROLL_ANIMATOR_H_

#include <optional>

#include "base/time/time.h"
#include "mitto/layout/scroll_offset_animation_curve.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ProgrammaticScrollAnimator final
    : public cppgc::GarbageCollected<ProgrammaticScrollAnimator> {
 public:
  using ScrollCallback = ScrollableArea::ScrollCallback;

  explicit ProgrammaticScrollAnimator(ScrollableArea& scrollable_area);
  ProgrammaticScrollAnimator(const ProgrammaticScrollAnimator&) = delete;
  ProgrammaticScrollAnimator& operator=(const ProgrammaticScrollAnimator&) =
      delete;
  ~ProgrammaticScrollAnimator();

  void Trace(cppgc::Visitor* visitor) const;

  // Both interrupt the scroll that runs. `on_finish` runs once, as this one
  // ends.
  void ScrollToOffsetWithoutAnimation(const ScrollOffset& offset,
                                      ScrollSourceType source_type);
  void AnimateToOffset(const ScrollOffset& offset,
                       ScrollSourceType source_type,
                       ScrollCallback on_finish);
  void CancelAnimation();

  bool HasRunningAnimation() const;
  const ScrollOffset& TargetOffset() const { return target_offset_; }
  // That of the last scroll.
  ScrollSourceType GetScrollSourceType() const { return source_type_; }
  // Whether a frame has something to do here.
  bool NeedsFrames() const { return run_state_ != RunState::kIdle; }

  // The steps of a frame, in the order they come in. What the compositor did
  // since the last one: ScrollableArea::DidCompositorScroll() and
  // NotifyCompositorAnimationFinished().
  void ApplyCompositorUpdate(base::TimeTicks frame_time);
  void TickAnimation(base::TimeTicks frame_time);
  // The end of the frame, whose layout is done.
  void UpdateCompositorAnimations(base::TimeTicks frame_time,
                                  base::TimeDelta frame_interval);

 private:
  // Those of Blink's that a scroll of a script can come to.
  enum class RunState {
    kIdle,
    kWaitingToSendToCompositor,
    kRunningOnCompositor,
    kRunningOnMainThread,
    kWaitingToCancelOnCompositor,
    kPostAnimationCleanup,
  };

  // cc::KeyframeModel, of the compositor.
  struct CompositorAnimation {
    ScrollOffsetAnimationCurve curve;
    // Null for that of the next frame.
    base::TimeTicks start_time;
    // Where the area was at the end of the last frame, as the compositor then
    // had it from the main thread.
    ScrollOffset committed_offset;
    // The main thread hears of the end a frame later.
    bool is_finished = false;
  };

  void ResetAnimationState();
  void AnimationFinished();
  // Runs what is to run as the scroll ends, unless it has.
  void RunOnFinish(ScrollableArea::ScrollCompletionMode mode);
  // Has the main thread scroll from where the area is.
  void RunOnMainThread();
  // ScrollAnimatorCompositorCoordinator::ScrollOffsetChanged().
  void ScrollOffsetChanged(const ScrollOffset& offset);

  const cppgc::Member<ScrollableArea> scrollable_area_;
  RunState run_state_ = RunState::kIdle;
  ScrollOffset target_offset_;
  ScrollSourceType source_type_ = ScrollSourceType::kNone;
  std::optional<ScrollOffsetAnimationCurve> animation_curve_;
  // Null until the first tick on the main thread.
  base::TimeTicks start_time_;
  std::optional<CompositorAnimation> compositor_animation_;
  // The last frame that heard of a move of one.
  base::TimeTicks last_compositor_frame_time_;
  ScrollCallback on_finish_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_PROGRAMMATIC_SCROLL_ANIMATOR_H_
