// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pending_user_input.h"

#include <stddef.h>

#include <map>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/circular_deque.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"

namespace mitto {
namespace {

// What waits for one window. The counts answer for a page that asks often what
// many moves wait before.
struct Queue {
  base::circular_deque<PendingUserInput::Event> events;
  size_t key_count = 0;
  // Of the events of the mouse, those that are not continuous.
  size_t discrete_count = 0;
};

// The one of the counts that `event` is in, or null.
size_t* CountOf(Queue& queue, const PendingUserInput::Event& event) {
  switch (event.attribution) {
    case PendingUserInput::Attribution::kUnknown:
      return nullptr;
    case PendingUserInput::Attribution::kTargetedFrame:
      return event.is_continuous ? nullptr : &queue.discrete_count;
    case PendingUserInput::Attribution::kFocusedFrame:
      return &queue.key_count;
  }
}

struct Queues {
  base::Lock lock;
  // Of each window that has any.
  std::map<uint64_t, Queue> by_window GUARDED_BY(lock);
};

Queues& GetQueues() {
  static base::NoDestructor<Queues> queues;
  return *queues;
}

}  // namespace

// static
void PendingUserInput::OnEnqueue(uint64_t window, const Event& event) {
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  Queue& queue = queues.by_window[window];
  queue.events.push_back(event);
  if (size_t* const count = CountOf(queue, event)) {
    ++*count;
  }
}

// static
void PendingUserInput::OnDequeue(uint64_t window) {
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  const auto found = queues.by_window.find(window);
  CHECK(found != queues.by_window.end());
  Queue& queue = found->second;
  if (size_t* const count = CountOf(queue, queue.events.front())) {
    --*count;
  }
  queue.events.pop_front();
  if (queue.events.empty()) {
    queues.by_window.erase(found);
  }
}

// static
void PendingUserInput::OnJoin(uint64_t window,
                              const std::vector<size_t>& indexes) {
  if (indexes.empty()) {
    return;
  }
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  const auto found = queues.by_window.find(window);
  CHECK(found != queues.by_window.end());
  Queue& queue = found->second;
  // In one pass, as thousands of moves may have joined before a key.
  base::circular_deque<Event> rest;
  auto joined = indexes.begin();
  for (size_t i = 0; i < queue.events.size(); ++i) {
    const Event& event = queue.events[i];
    if (joined == indexes.end() || *joined != i) {
      rest.push_back(event);
      continue;
    }
    ++joined;
    if (size_t* const count = CountOf(queue, event)) {
      --*count;
    }
  }
  CHECK(joined == indexes.end());
  queue.events = std::move(rest);
  if (queue.events.empty()) {
    queues.by_window.erase(found);
  }
}

// static
bool PendingUserInput::HasKey(uint64_t window) {
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  const auto found = queues.by_window.find(window);
  return found != queues.by_window.end() && found->second.key_count > 0;
}

std::vector<gfx::PointF> PendingUserInput::Positions(uint64_t window,
                                                     bool include_continuous) {
  std::vector<gfx::PointF> positions;
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  const auto found = queues.by_window.find(window);
  if (found == queues.by_window.end() ||
      (!include_continuous && found->second.discrete_count == 0)) {
    return positions;
  }
  for (const Event& event : found->second.events) {
    if (event.attribution == Attribution::kTargetedFrame &&
        (include_continuous || !event.is_continuous)) {
      positions.push_back(event.position);
    }
  }
  return positions;
}

}  // namespace mitto
