// Copyright (c) 2011, Google Inc. All rights reserved.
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
//
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The scroll of a key in one scrollable area, which takes nine sixtieths of a
// second. A key that comes while it runs turns it towards a new end, at the
// speed that it has, and a script that moves the box meanwhile moves the rest
// of the scroll with it.
//
// Chrome runs it on its compositor or on the main thread, as it does a script's
// smooth scroll. ProgrammaticScrollAnimator says how a script tells the two
// apart. The clock of this one starts with the key, not with a frame.
//
// The scrolls of the wheel, which last as long as they go far, are not here.
//
// Upstream: third_party/blink/renderer/core/scroll/scroll_animator.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_animator.h
// Upstream: third_party/blink/renderer/core/scroll/scroll_animator_compositor_coordinator.cc
// Upstream: third_party/blink/renderer/core/scroll/scroll_animator_compositor_coordinator.h

#ifndef MITTO_LAYOUT_SCROLL_ANIMATOR_H_
#define MITTO_LAYOUT_SCROLL_ANIMATOR_H_

#include <optional>

#include "base/time/time.h"
#include "mitto/layout/scroll_offset_animation_curve.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/vector2d.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ScrollAnimator final : public cppgc::GarbageCollected<ScrollAnimator> {
 public:
  using ScrollCallback = ScrollableArea::ScrollCallback;

  explicit ScrollAnimator(ScrollableArea& scrollable_area);
  ScrollAnimator(const ScrollAnimator&) = delete;
  ScrollAnimator& operator=(const ScrollAnimator&) = delete;
  ~ScrollAnimator();

  void Trace(cppgc::Visitor* visitor) const;

  // How much of `delta` the content reaches from where the scroll that runs
  // ends, or from where the area is.
  ScrollOffset ComputeDeltaToConsume(const ScrollOffset& delta) const;
  // Scrolls that much. Returns whether a scroll runs then. `on_finish` runs
  // once, as the scroll ends or another takes its place, or at once if none
  // runs.
  bool UserScroll(const ScrollOffset& delta,
                  ScrollSourceType source_type,
                  ScrollCallback on_finish);
  // The area has moved by `adjustment` for another reason than this scroll.
  void AdjustAnimation(const gfx::Vector2d& adjustment);
  void CancelAnimation();

  // That of the last scroll.
  ScrollSourceType GetScrollSourceType() const { return source_type_; }

  bool HasRunningAnimation() const;
  // Whether a frame has something to do here.
  bool NeedsFrames() const { return run_state_ != RunState::kIdle; }

  // The steps of a frame, as ProgrammaticScrollAnimator's.
  void ApplyCompositorUpdate(base::TimeTicks frame_time);
  void TickAnimation(base::TimeTicks frame_time);
  void UpdateCompositorAnimations();

 private:
  // Blink's, but that for a takeover, which the end of a frame does at once.
  enum class RunState {
    kIdle,
    kWaitingToSendToCompositor,
    kRunningOnCompositor,
    kRunningOnMainThread,
    kRunningOnCompositorButNeedsUpdate,
    kWaitingToCancelOnCompositor,
    kPostAnimationCleanup,
    kWaitingToCancelOnCompositorButNewScroll,
    kRunningOnCompositorButNeedsAdjustment,
  };

  // cc::KeyframeModel, of the compositor.
  struct CompositorAnimation {
    ScrollOffsetAnimationCurve curve;
    base::TimeTicks start_time;
    // Where the area was at the end of the last frame, as the compositor then
    // had it from the main thread.
    ScrollOffset committed_offset;
    // The main thread hears of the end once the frame is over.
    bool is_finished = false;
  };

  ScrollOffset DesiredTargetOffset() const;
  bool WillAnimateToOffset(const ScrollOffset& target_offset);
  // Returns false if no frames come, and the area is at its target then.
  bool RegisterAndScheduleAnimation();
  void ResetAnimationState();
  // Runs what is to run as the scroll ends, unless it has.
  void RunOnFinish(ScrollableArea::ScrollCompletionMode mode);
  void ScrollOffsetChanged(const ScrollOffset& offset);

  const cppgc::Member<ScrollableArea> scrollable_area_;
  RunState run_state_ = RunState::kIdle;
  ScrollOffset target_offset_;
  ScrollSourceType source_type_ = ScrollSourceType::kNone;
  std::optional<ScrollOffsetAnimationCurve> animation_curve_;
  base::TimeTicks start_time_;
  std::optional<CompositorAnimation> compositor_animation_;
  ScrollCallback on_finish_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLL_ANIMATOR_H_
