// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/intersection_observation.h"

#include <vector>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_intersection_observer_data.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/intersection_geometry.h"
#include "mitto/dom/intersection_observer.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/intersection_observer_entry.h"
#include "mitto/style/length.h"

namespace mitto {

IntersectionObservation::IntersectionObservation(IntersectionObserver& observer,
                                                 Element& target)
    : observer_(&observer), target_(&target) {}

IntersectionObservation::~IntersectionObservation() = default;

void IntersectionObservation::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(observer_);
  visitor->Trace(target_);
  visitor->Trace(tracker_);
  entries_.Trace(visitor);
}

void IntersectionObservation::ComputeIntersection(
    ComputeFlags flags,
    ComputeIntersectionsContext& context) {
  if (!CanCompute()) {
    return;
  }
  if (flags.Has(observer_->RootIsImplicit()
                    ? kImplicitRootObserversNeedUpdate
                    : kExplicitRootObserversNeedUpdate)) {
    needs_update_ = true;
  }
  if (!needs_update_ || MaybeDelayAndReschedule(context)) {
    return;
  }

  last_run_time_ = context.GetMonotonicTime();
  needs_update_ = false;

  // The policy for honoring margins is the same as that for reporting root
  // bounds.
  const bool reports_root_bounds =
      flags.Has(kReportImplicitRootBounds) || !observer_->RootIsImplicit();
  const std::vector<Length> empty_margin;
  const IntersectionGeometry geometry(
      observer_->Root(), *target_,
      reports_root_bounds ? observer_->RootMarginLengths() : empty_margin,
      observer_->ThresholdValues(),
      reports_root_bounds ? observer_->ScrollMarginLengths() : empty_margin,
      context.GetRootGeometry(*observer_), context.GetPaintProperties());
  ProcessIntersectionGeometry(geometry, reports_root_bounds, context);
}

void IntersectionObservation::TakeRecords(
    HeapVector<IntersectionObserverEntry>& entries) {
  for (size_t i = 0; i < entries_.size(); ++i) {
    entries.push_back(entries_[i]);
  }
  entries_.clear();
}

void IntersectionObservation::Disconnect() {
  DCHECK(observer_);
  if (target_) {
    target_->EnsureIntersectionObserverData().RemoveObservation(*this);
  }
  entries_.clear();
  observer_ = nullptr;
}

bool IntersectionObservation::CanCompute() const {
  return target_ && observer_ && observer_->RootIsValid() &&
         observer_->GetWindow();
}

bool IntersectionObservation::MaybeDelayAndReschedule(
    ComputeIntersectionsContext& context) const {
  if (last_run_time_.is_null()) {
    return false;
  }
  const base::TimeDelta delay =
      observer_->DelayTime() - (context.GetMonotonicTime() - last_run_time_);
  if (!delay.is_positive()) {
    return false;
  }
  context.UpdateNextRunDelay(delay);
  return true;
}

void IntersectionObservation::ProcessIntersectionGeometry(
    const IntersectionGeometry& geometry,
    bool reports_root_bounds,
    ComputeIntersectionsContext& context) {
  if (last_threshold_index_ == geometry.ThresholdIndex()) {
    return;
  }
  last_threshold_index_ = geometry.ThresholdIndex();
  const bool had_entries = !entries_.empty();
  entries_.push_back(bindings::MakeGarbageCollected<IntersectionObserverEntry>(
      geometry, context.GetTimeStamp(*observer_), reports_root_bounds,
      *target_));
  if (!had_entries) {
    observer_->ReportUpdates(*this);
  }
}

}  // namespace mitto
