// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/idle_deadline.h"

#include "mitto/bindings/v8_idle_deadline.h"
#include "mitto/dom/performance.h"

namespace mitto {

IdleDeadline::IdleDeadline(base::TimeTicks deadline,
                           bool did_timeout,
                           bool cross_origin_isolated_capability)
    : deadline_(deadline),
      cross_origin_isolated_capability_(cross_origin_isolated_capability),
      did_timeout_(did_timeout) {}

IdleDeadline::~IdleDeadline() = default;

const bindings::WrapperTypeInfo* IdleDeadline::GetWrapperTypeInfo() const {
  return &bindings::V8IdleDeadline::kWrapperTypeInfo;
}

double IdleDeadline::TimeRemaining() const {
  // MainThreadSchedulerImpl::ShouldYieldForHighPriorityWork(): only touches and
  // gestures make it yield, which a Page has none of, and no key does.
  const base::TimeDelta time_remaining = deadline_ - base::TimeTicks::Now();
  if (time_remaining.is_negative()) {
    return 0;
  }
  return Performance::ClampTimeResolution(time_remaining,
                                          cross_origin_isolated_capability_);
}

}  // namespace mitto
