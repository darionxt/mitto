// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/input_queue.h"

#include <stddef.h>

#include <utility>
#include <variant>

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

void InputQueue::JoinInput(
    uint64_t window,
    base::FunctionRef<bool(const WebMouseEvent&)> join_move,
    base::FunctionRef<bool(const WebMouseWheelEvent&)> join_wheel) {
  TakePushed();
  bool joins_moves = true;
  bool joins_wheels = true;
  // Of the events for `window` that PendingUserInput has.
  size_t index = 0;
  for (InputStep& step : steps_) {
    if (!joins_moves && !joins_wheels) {
      return;
    }
    if (step.window != window) {
      continue;
    }
    bool has_joined = false;
    if (const auto* const mouse = std::get_if<InputStep::Mouse>(&step.what)) {
      joins_moves = joins_moves && join_move(mouse->event);
      has_joined = joins_moves;
    } else if (const auto* const wheel =
                   std::get_if<InputStep::Wheel>(&step.what)) {
      joins_wheels = joins_wheels && join_wheel(wheel->event);
      has_joined = joins_wheels;
    } else if (!std::holds_alternative<WebKeyboardEvent>(step.what)) {
      continue;
    }
    if (has_joined) {
      PendingUserInput::OnDequeue(window, index);
      step.what = InputStep::Joined();
    } else {
      ++index;
    }
  }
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
