// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/element_intersection_observer_data.h"

#include <stddef.h>

#include "base/check.h"
#include "mitto/dom/intersection_observation.h"
#include "mitto/dom/intersection_observer.h"
#include "mitto/dom/intersection_observer_controller.h"

namespace mitto {

ElementIntersectionObserverData::ElementIntersectionObserverData() = default;
ElementIntersectionObserverData::~ElementIntersectionObserverData() = default;

void ElementIntersectionObserverData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(observations_);
  visitor->Trace(observers_);
}

IntersectionObservation* ElementIntersectionObserverData::GetObservationFor(
    const IntersectionObserver& observer) const {
  for (size_t i = 0; i < observations_.size(); ++i) {
    if (observations_[i]->Observer() == &observer) {
      return observations_[i];
    }
  }
  return nullptr;
}

void ElementIntersectionObserverData::AddObservation(
    IntersectionObservation& observation) {
  DCHECK(!GetObservationFor(*observation.Observer()));
  // Those whose root the collector has taken are of no use any more.
  observations_.EraseIf(
      [](const IntersectionObservation* each) { return !each->Observer(); });
  observations_.push_back(&observation);
}

void ElementIntersectionObserverData::RemoveObservation(
    const IntersectionObservation& observation) {
  observations_.EraseIf([&observation](const IntersectionObservation* each) {
    return each == &observation;
  });
}

void ElementIntersectionObserverData::AddObserver(
    IntersectionObserver& observer) {
  observers_.PushBackInPlaceOfGone(&observer);
}

void ElementIntersectionObserverData::TrackWithController(
    IntersectionObserverController& controller) {
  bool is_empty = true;
  for (size_t i = 0; i < observations_.size(); ++i) {
    if (observations_[i]->Observer()) {
      controller.AddTrackedObservation(*observations_[i]);
      is_empty = false;
    }
  }
  for (size_t i = 0; i < observers_.size(); ++i) {
    if (observers_[i]) {
      controller.AddTrackedObserver(*observers_[i]);
      is_empty = false;
    }
  }
  if (!is_empty) {
    controller.RequestUpdate();
  }
}

}  // namespace mitto
