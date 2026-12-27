// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The steps of an InputPlayer that wait for the main thread, as Blink's
// MainThreadEventQueue holds the events that the compositor thread hands it.
//
// Upstream: third_party/blink/renderer/platform/widget/input/main_thread_event_queue.cc
// Upstream: third_party/blink/renderer/platform/widget/input/main_thread_event_queue_task_list.cc

#ifndef MITTO_PAGE_INPUT_QUEUE_H_
#define MITTO_PAGE_INPUT_QUEUE_H_

#include <stdint.h>

#include <optional>

#include "base/containers/circular_deque.h"
#include "base/functional/function_ref.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/page/input_player.h"

namespace mitto {

class InputQueue {
 public:
  InputQueue();
  InputQueue(const InputQueue&) = delete;
  InputQueue& operator=(const InputQueue&) = delete;
  ~InputQueue();

  // On the player's thread, which then posts the task that takes the step.
  void Push(InputStep step);

  // The rest is on the main thread. Each step in its turn, one to a task.
  InputStep Pop();

  // MainThreadEventQueueTaskList::Enqueue(): a move joins the last event of the
  // mouse that waits, whatever else has come between them, such as a key, and a
  // turn of the wheel the last one of the wheel. So while such events of
  // `window` wait for their frame, and other input is to go out behind them,
  // those of the mouse behind that go to `join_move` first and those of the
  // wheel to `join_wheel`, each up to one that joins nothing, for which
  // they return none and false. In the place of each that does stays an
  // InputStep::Joined, which `join_move` returns.
  void JoinInput(
      uint64_t window,
      base::FunctionRef<std::optional<InputStep::Joined>(const WebMouseEvent&)>
          join_move,
      base::FunctionRef<bool(const WebMouseWheelEvent&)> join_wheel);

 private:
  void TakePushed();

  base::Lock lock_;
  base::circular_deque<InputStep> pushed_ GUARDED_BY(lock_);
  // The main thread's: those before `pushed_`.
  base::circular_deque<InputStep> steps_;
};

}  // namespace mitto

#endif  // MITTO_PAGE_INPUT_QUEUE_H_
