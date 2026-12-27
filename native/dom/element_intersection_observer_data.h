// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The IntersectionObservers that have to do with an element: those that observe
// it, and those that have it as their root.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/element_intersection_observer_data.h
// Upstream: third_party/blink/renderer/core/intersection_observer/element_intersection_observer_data.cc

#ifndef MITTO_DOM_ELEMENT_INTERSECTION_OBSERVER_DATA_H_
#define MITTO_DOM_ELEMENT_INTERSECTION_OBSERVER_DATA_H_

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class IntersectionObservation;
class IntersectionObserver;
class IntersectionObserverController;

class ElementIntersectionObserverData final
    : public cppgc::GarbageCollected<ElementIntersectionObserverData> {
 public:
  ElementIntersectionObserverData();
  ~ElementIntersectionObserverData();

  void Trace(cppgc::Visitor* visitor) const;

  // The observation of the element by `observer`, or null.
  IntersectionObservation* GetObservationFor(
      const IntersectionObserver& observer) const;
  void AddObservation(IntersectionObservation& observation);
  void RemoveObservation(const IntersectionObservation& observation);
  // `observer` has the element as its root.
  void AddObserver(IntersectionObserver& observer);

  // The element is in the document of `controller` now.
  void TrackWithController(IntersectionObserverController& controller);

 private:
  // At most one for each observer, which it holds while its root lives.
  HeapVector<IntersectionObservation> observations_;
  // Weak, as an observer that no script reaches and that observes nothing may
  // go.
  WeakHeapVector<IntersectionObserver> observers_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_INTERSECTION_OBSERVER_DATA_H_
