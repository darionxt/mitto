// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/intersection_observation.h"

#include <vector>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/element_intersection_observer_data.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/intersection_geometry.h"
#include "mitto/dom/intersection_observer.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/intersection_observer_entry.h"
#include "mitto/dom/window.h"
#include "mitto/style/length.h"

namespace mitto {

namespace {

// The rects of an entry for the implicit root also go by the boxes of the
// frames that `target` is in.
void ReportKnownGapsOfRects(const IntersectionObserver& observer,
                            const Element& target) {
  const Element* element = &target;
  while (element) {
    ReportIfKnownGapOfRects(*element, "IntersectionObserver.prototype.observe");
    const Window* const window = element->GetDocument().DefaultView();
    const Frame* const frame =
        observer.RootIsImplicit() && window ? window->GetFrame() : nullptr;
    element = frame ? frame->Owner() : nullptr;
  }
}

}  // namespace

IntersectionObservation::IntersectionObservation(IntersectionObserver& observer,
                                                 const Node& root_or_target,
                                                 Element& target)
    : observer_(&root_or_target, &observer), target_(&target) {}

IntersectionObservation::~IntersectionObservation() = default;

void IntersectionObservation::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(observer_);
  visitor->Trace(target_);
  visitor->Trace(tracker_);
  visitor->Trace(entries_);
}

void IntersectionObservation::ComputeIntersection(
    ComputeFlags flags,
    ComputeIntersectionsContext& context) {
  if (!CanCompute()) {
    return;
  }
  const IntersectionObserver& observer = *Observer();
  if (flags.Has(observer.RootIsImplicit() ? kImplicitRootObserversNeedUpdate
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
      flags.Has(kReportImplicitRootBounds) || !observer.RootIsImplicit();
  const std::vector<Length> empty_margin;
  IntersectionGeometry::Flags geometry_flags;
  if (!observer.IsForScript()) {
    geometry_flags.Put(IntersectionGeometry::Flag::kRespectFilters);
  }
  if (observer.TrackVisibility()) {
    geometry_flags.Put(IntersectionGeometry::Flag::kShouldComputeVisibility);
  }
  const IntersectionGeometry geometry(
      observer.Root(), *target_,
      reports_root_bounds ? observer.RootMarginLengths() : empty_margin,
      observer.ThresholdValues(), /*target_margin=*/empty_margin,
      reports_root_bounds ? observer.ScrollMarginLengths() : empty_margin,
      geometry_flags, context.GetRootGeometry(observer),
      context.GetFramePlaces());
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
  DCHECK(Observer());
  if (target_) {
    target_->EnsureIntersectionObserverData().RemoveObservation(*this);
  }
  entries_.clear();
  observer_.key = nullptr;
  observer_.value = nullptr;
}

bool IntersectionObservation::CanCompute() const {
  return target_ && Observer() && Observer()->RootIsValid() &&
         Observer()->GetWindow();
}

bool IntersectionObservation::MaybeDelayAndReschedule(
    ComputeIntersectionsContext& context) const {
  if (last_run_time_.is_null()) {
    return false;
  }
  const base::TimeDelta delay =
      Observer()->DelayTime() - (context.GetMonotonicTime() - last_run_time_);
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
  if (last_threshold_index_ == geometry.ThresholdIndex() &&
      last_is_visible_ == geometry.IsVisible()) {
    return;
  }
  last_threshold_index_ = geometry.ThresholdIndex();
  last_is_visible_ = geometry.IsVisible();
  // The collector may run as the entry is made.
  IntersectionObserver& observer = *Observer();
  const bool had_entries = !entries_.empty();
  entries_.push_back(bindings::MakeGarbageCollected<IntersectionObserverEntry>(
      geometry, context.GetTimeStamp(observer), reports_root_bounds, *target_));
  if (observer.IsForScript()) {
    ReportKnownGapsOfRects(observer, *target_);
  }
  if (!had_entries) {
    observer.ReportUpdates(*this);
  }
}

}  // namespace mitto
