// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The user's input events that wait for the main thread, which
// navigator.scheduling.isInputPending() asks about, and which frame each is
// for.
//
// Upstream: third_party/blink/public/common/input/web_input_event_attribution.h
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/pending_user_input.h
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/pending_user_input.cc

#ifndef MITTO_DOM_PENDING_USER_INPUT_H_
#define MITTO_DOM_PENDING_USER_INPUT_H_

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "ui/gfx/geometry/point_f.h"

namespace mitto {

class PendingUserInput {
 public:
  // WebInputEventAttribution's types: nobody hears of a kUnknown.
  enum class Attribution { kUnknown, kTargetedFrame, kFocusedFrame };

  struct Event {
    Attribution attribution = Attribution::kUnknown;
    // Whether it is one of many, as a move of the mouse is, which a page hears
    // of only if it asks for those too.
    bool is_continuous = false;
    // Where a kTargetedFrame is, from the top left of the window's viewport, in
    // the pixels of the display. Chrome's compositor finds the frame there as
    // the event comes, and here the main thread does when a page asks.
    gfx::PointF position;
  };

  // An event for the Page's window `window` goes to the end of the main
  // thread's queue, on any thread. The first of those for the window goes out
  // of it again as the main thread begins to handle it.
  static void OnEnqueue(uint64_t window, const Event& event);
  static void OnDequeue(uint64_t window);
  // Those at `indexes`, in their order, go out as they join one before them.
  static void OnJoin(uint64_t window, const std::vector<size_t>& indexes);
  // Whether one of those that wait for `window` is a kFocusedFrame.
  static bool HasKey(uint64_t window);
  // Where the kTargetedFrames are that wait for `window`, in their order,
  // without those that are continuous unless `include_continuous`.
  static std::vector<gfx::PointF> Positions(uint64_t window,
                                            bool include_continuous);
};

}  // namespace mitto

#endif  // MITTO_DOM_PENDING_USER_INPUT_H_
