// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How many of the user's input events wait for the main thread, which
// navigator.scheduling.isInputPending() asks. Keys, which are for the focused
// frame, are the only ones a Page has yet, so there is no attribution to keep.
//
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/pending_user_input.h
// Upstream: third_party/blink/renderer/platform/scheduler/main_thread/pending_user_input.cc

#ifndef MITTO_DOM_PENDING_USER_INPUT_H_
#define MITTO_DOM_PENDING_USER_INPUT_H_

#include <stdint.h>

namespace mitto {

class PendingUserInput {
 public:
  // Whether an event is one of many, as a move of the mouse is, which a page
  // hears of only if it asks for those too.
  enum class Kind { kDiscrete, kContinuous };

  // An event goes into the main thread's queue, on any thread, and out of it
  // again as the main thread begins to handle it.
  static void OnEnqueue(uint64_t window, Kind kind);
  static void OnDequeue(uint64_t window, Kind kind);
  // Whether any waits that is for the Page's window `window`.
  static bool HasPending(uint64_t window, Kind kind);
};

}  // namespace mitto

#endif  // MITTO_DOM_PENDING_USER_INPUT_H_
