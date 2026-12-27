// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/input_queue.h"

#include <stddef.h>

#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/web_keyboard_event.h"

namespace mitto {

InputQueue::InputQueue() = default;

InputQueue::~InputQueue() = default;

void InputQueue::Push(InputStep step) {
  const base::AutoLock lock(lock_);
  pushed_.push_back(std::move(step));
}

InputStep InputQueue::Pop() {
  if (steps_.empty()) {
    TakePushed();
  }
  InputStep step = std::move(steps_.front());
  steps_.pop_front();
  return step;
}

void InputQueue::JoinMoves(
    uint64_t window,
    base::FunctionRef<std::optional<InputStep::Joined>(const WebMouseEvent&)>
        join) {
  TakePushed();
  // Of the events for `window` that PendingUserInput has.
  size_t index = 0;
  std::vector<size_t> indexes;
  for (InputStep& step : steps_) {
    if (step.window != window) {
      continue;
    }
    if (std::holds_alternative<WebKeyboardEvent>(step.what)) {
      ++index;
    } else if (const auto* const mouse =
                   std::get_if<InputStep::Mouse>(&step.what)) {
      std::optional<InputStep::Joined> joined = join(mouse->event);
      if (!joined) {
        break;
      }
      if (mouse->comes_twice) {
        // One like it has just joined, so this one joins too.
        const std::optional<InputStep::Joined> second = join(mouse->event);
        CHECK(second);
        joined->has_raw_update |= second->has_raw_update;
      }
      indexes.push_back(index++);
      step.what = *joined;
    }
  }
  PendingUserInput::OnJoin(window, indexes);
}

void InputQueue::TakePushed() {
  base::circular_deque<InputStep> pushed;
  {
    const base::AutoLock lock(lock_);
    pushed.swap(pushed_);
  }
  for (InputStep& step : pushed) {
    steps_.push_back(std::move(step));
  }
}

}  // namespace mitto
