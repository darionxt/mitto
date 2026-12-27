// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The animations of a document: its timelines and the clock that they go by,
// the animations that wait to start, and the steps that a frame runs for them.
//
// Every animation is Blink's of the main thread: none runs on a compositor.
//
// Upstream: third_party/blink/renderer/core/animation/document_animations.h
// Upstream: third_party/blink/renderer/core/animation/document_animations.cc
// Upstream: third_party/blink/renderer/core/animation/pending_animations.h
// Upstream: third_party/blink/renderer/core/animation/pending_animations.cc
// Upstream: third_party/blink/renderer/core/page/page_animator.cc

#ifndef MITTO_DOM_ANIMATION_DOCUMENT_ANIMATIONS_H_
#define MITTO_DOM_ANIMATION_DOCUMENT_ANIMATIONS_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/time/time.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Animation;
class AnimationFrameController;
class AnimationTimeline;
class Document;
class DocumentTimeline;
class Node;
enum class TimingUpdateReason;

class DocumentAnimations final
    : public cppgc::GarbageCollected<DocumentAnimations> {
 public:
  explicit DocumentAnimations(Document& document);
  DocumentAnimations(const DocumentAnimations&) = delete;
  DocumentAnimations& operator=(const DocumentAnimations&) = delete;
  ~DocumentAnimations();

  void Trace(cppgc::Visitor* visitor) const;

  // The document's own timeline, `document.timeline`.
  DocumentTimeline& Timeline();
  // One that a script made for the document, which this does not keep alive.
  void AddTimeline(AnimationTimeline& timeline);

  AnimationClock& Clock() { return clock_; }
  // The time of the clock, or null before the document's first frame.
  base::TimeTicks CurrentTime();

  // The time that a frame which begins was given. The clock has the same, but
  // for one from before the navigation that loaded the document.
  void SetFrameTime(base::TimeTicks time) { frame_time_ = time; }

  // LocalFrameView::ScheduleAnimation(): asks for a frame.
  void ScheduleFrame();
  // Whether a timeline is to ask for one once a delay has passed.
  bool WaitsToWake() const;

  // PendingAnimations::Add(): `animation` starts, or pauses, at the end of the
  // next frame.
  void AddPending(Animation& animation);

  // The number of the next style change that starts transitions, by which
  // those are ordered.
  uint64_t IncrementTransitionGeneration() { return ++transition_generation_; }

  // Whether `animation` lives on though nothing else holds it, as Blink's
  // HasPendingActivity() keeps one that a script may yet hear from.
  void SetKeptAlive(Animation& animation, bool is_kept_alive);

  // The steps of a frame, before its events:
  // https://drafts.csswg.org/web-animations-1/#update-animations-and-send-events
  // They end with a microtask checkpoint, which may take the document away.
  void UpdateAnimationTimingForAnimationFrame();
  // And at its end, once the styles are up to date: the animations that wait
  // start, and the next frame that one needs is asked for.
  void UpdateAnimations();

  // Brings the animations up to date outside a frame, for what reads the
  // document's styles.
  void UpdateAnimationTimingIfNeeded();

  // The animations of any document of the page that are current or in effect
  // and whose target is in the tree of `tree_scope`, a document or a shadow
  // root, in composite order, but for those that `is_wanted` refuses. The
  // caller's handle scope keeps them alive.
  // https://drafts.csswg.org/web-animations-1/#dom-documentorshadowroot-getanimations
  std::vector<Animation*> GetAnimations(
      const Node& tree_scope,
      base::FunctionRef<bool(const Animation&)> is_wanted =
          [](const Animation& animation) { return true; });

 private:
  AnimationFrameController* GetAnimationFrames() const;
  // Holds them, as nothing else may hold one that a script made, while an
  // update of its animations may allocate. Allocates nothing on the C++ heap,
  // so that a caller may meanwhile have animations that nothing holds.
  std::vector<cppgc::Persistent<AnimationTimeline>> Timelines() const;
  void UpdateAnimationTiming(TimingUpdateReason reason);
  void AppendAnimationsTargeting(const Node& tree_scope,
                                 std::vector<Animation*>& animations) const;
  // https://drafts.csswg.org/web-animations-1/#removing-replaced-animations
  void RemoveReplacedAnimations();
  // PendingAnimations::Update(), in a frame or not.
  void StartPendingAnimations(bool is_in_frame);
  // Whether those of `animations` that start in this frame do so at its own
  // time and not at that of their timelines, which is coarsened and has 0 for a
  // frame from before the navigation.
  bool StartAtFrameTime(const std::vector<Animation*>& animations);
  // Whether an animation that Chrome's compositor would run ends in this frame
  // though its timeline needs no other. The compositor's word of it takes one.
  bool HasFinishOnCompositor();
  // Whether another animation keeps `animation`, which has an effect, off the
  // compositor.
  bool HasIncompatibleAnimations(const Animation& animation) const;

  const cppgc::Member<Document> document_;
  AnimationClock clock_;
  base::TimeTicks frame_time_;
  // The task that last asked whether the document has had time for a frame.
  std::optional<uint32_t> task_of_first_frame_check_;
  cppgc::Member<DocumentTimeline> timeline_;
  WeakHeapVector<AnimationTimeline> timelines_of_scripts_;
  HeapVector<Animation> pending_;
  bool has_task_for_pending_ = false;
  HeapVector<Animation> kept_alive_;
  uint64_t transition_generation_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_DOCUMENT_ANIMATIONS_H_
