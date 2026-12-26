// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pending_user_input.h"

#include <map>
#include <vector>

#include "base/check.h"
#include "base/containers/circular_deque.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"

namespace mitto {
namespace {

// The events of each window that has any.
struct Queues {
  base::Lock lock;
  std::map<uint64_t, base::circular_deque<PendingUserInput::Event>> by_window
      GUARDED_BY(lock);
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
  queues.by_window[window].push_back(event);
}

// static
void PendingUserInput::OnDequeue(uint64_t window) {
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  const auto found = queues.by_window.find(window);
  CHECK(found != queues.by_window.end());
  found->second.pop_front();
  if (found->second.empty()) {
    queues.by_window.erase(found);
  }
}

// static
std::vector<PendingUserInput::Event> PendingUserInput::Pending(
    uint64_t window) {
  Queues& queues = GetQueues();
  const base::AutoLock lock(queues.lock);
  const auto found = queues.by_window.find(window);
  if (found == queues.by_window.end()) {
    return {};
  }
  return {found->second.begin(), found->second.end()};
}

}  // namespace mitto
