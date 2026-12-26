// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pending_user_input.h"

#include <map>
#include <utility>

#include "base/check.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"

namespace mitto {
namespace {

// How many events of each window and kind wait, none of them 0.
struct Counts {
  base::Lock lock;
  std::map<std::pair<uint64_t, PendingUserInput::Kind>, int> by_window
      GUARDED_BY(lock);
};

Counts& GetCounts() {
  static base::NoDestructor<Counts> counts;
  return *counts;
}

}  // namespace

// static
void PendingUserInput::OnEnqueue(uint64_t window, Kind kind) {
  Counts& counts = GetCounts();
  const base::AutoLock lock(counts.lock);
  ++counts.by_window[{window, kind}];
}

// static
void PendingUserInput::OnDequeue(uint64_t window, Kind kind) {
  Counts& counts = GetCounts();
  const base::AutoLock lock(counts.lock);
  const auto found = counts.by_window.find({window, kind});
  CHECK(found != counts.by_window.end());
  if (--found->second == 0) {
    counts.by_window.erase(found);
  }
}

// static
bool PendingUserInput::HasPending(uint64_t window, Kind kind) {
  Counts& counts = GetCounts();
  const base::AutoLock lock(counts.lock);
  return counts.by_window.contains({window, kind});
}

}  // namespace mitto
