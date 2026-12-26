// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pending_user_input.h"

#include <atomic>

#include "base/check_op.h"

namespace mitto {
namespace {

constinit std::atomic<int> g_discrete_events = 0;

}  // namespace

// static
void PendingUserInput::OnEnqueue() {
  g_discrete_events.fetch_add(1, std::memory_order_relaxed);
}

// static
void PendingUserInput::OnDequeue() {
  const int before = g_discrete_events.fetch_sub(1, std::memory_order_relaxed);
  DCHECK_GT(before, 0);
}

// static
bool PendingUserInput::HasPending() {
  return g_discrete_events.load(std::memory_order_relaxed) > 0;
}

}  // namespace mitto
