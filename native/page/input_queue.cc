// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/input_queue.h"

#include <stddef.h>

#include <utility>
#include <variant>
#include <vector>

#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/web_keyboard_event.h"

namespace mitto {

InputQueue::InputQueue() = default;

InputQueue::~InputQueue() = default;

void InputQueue::Push(InputStep step) {
  const base::AutoLock lock(lock_);
  steps_.push_back(std::move(step));
}

InputStep InputQueue::Pop() {
  const base::AutoLock lock(lock_);
  InputStep step = std::move(steps_.front());
  steps_.pop_front();
  return step;
}

std::vector<WebMouseEvent> InputQueue::TakeMovesThatJoin(
    uint64_t window,
    const WebMouseEvent& last) {
  std::vector<WebMouseEvent> moves;
  // Of the events for `window` that PendingUserInput counts.
  size_t index = 0;
  const base::AutoLock lock(lock_);
  for (InputStep& step : steps_) {
    if (step.window != window) {
      continue;
    }
    if (std::holds_alternative<WebKeyboardEvent>(step.what)) {
      ++index;
    } else if (const auto* const mouse =
                   std::get_if<InputStep::Mouse>(&step.what)) {
      if (!last.CanCoalesce(mouse->event)) {
        break;
      }
      moves.push_back(mouse->event);
      PendingUserInput::OnDequeue(window, index);
      step.what = InputStep::Joined();
    }
  }
  return moves;
}

}  // namespace mitto
