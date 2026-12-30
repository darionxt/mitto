// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The animation frames of a page's documents, as Blink's PageAnimator runs
// them: one frame for every document in a top-level frame's tree, which runs
// each of the HTML Standard's rendering steps for all of them before the next
// step, in the order of the frame tree, each frame before its children and
// the children in the order they were made. A document whose own rendering
// has not begun takes no part, as Blink's throttled frame views take none, and
// no document gets a frame while the top-level document's rendering waits, as
// Chrome's compositor begins no main frame then.
//
// Upstream: third_party/blink/renderer/core/page/page_animator.h
// Upstream: third_party/blink/renderer/core/page/page_animator.cc

#ifndef MITTO_DOM_PAGE_ANIMATOR_H_
#define MITTO_DOM_PAGE_ANIMATOR_H_

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"

namespace mitto {

class Frame;

class PageAnimator {
 public:
  // The animator of `top`'s tree, which `top` holds.
  explicit PageAnimator(Frame& top);

  PageAnimator(const PageAnimator&) = delete;
  PageAnimator& operator=(const PageAnimator&) = delete;

  ~PageAnimator();

  // ChromeClient::ScheduleAnimation(): asks the event loop for a frame, if a
  // document that takes part waits for one, or moves of the mouse do, and the
  // top-level document's rendering has begun.
  void ScheduleAnimationIfNeeded();
  // The same for a change that the display is to show, and for who waits to
  // hear of that. A frame that is being made shows it as well, and asks for no
  // other.
  void ScheduleVisualUpdate();
  // ScheduleVisualUpdate(), as a layout or a scroll may have brought something
  // else under the mouse, which rests. Blink has one for each change of what
  // the display shows.
  void ScheduleHoverUpdate();

  // Blink has a frame for each change of what the display shows, and a Page
  // only for what waits for one. So as input comes, what changed before it is
  // on the display, unless a frame is on its way.
  void AssumeChangesShown();

 private:
  void ServiceScriptedAnimations(base::TimeTicks frame_time);

  const raw_ref<Frame> top_;
  bool frame_requested_ = false;
  bool needs_hover_update_ = false;
  bool servicing_animations_ = false;
  base::WeakPtrFactory<PageAnimator> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_DOM_PAGE_ANIMATOR_H_
