// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An element that a ResizeObserver observes, the box that it goes by, and how
// large that was when the observer last heard of it.
//
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observation.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observation.cc

#ifndef MITTO_DOM_RESIZE_OBSERVATION_H_
#define MITTO_DOM_RESIZE_OBSERVATION_H_

#include <stddef.h>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/resize_observer_utilities.h"
#include "mitto/layout/geometry/logical_size.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class ResizeObserver;

class ResizeObservation final
    : public cppgc::GarbageCollected<ResizeObservation> {
 public:
  ResizeObservation(Element& target,
                    ResizeObserver& observer,
                    ResizeObserverBoxOptions observed_box);
  ~ResizeObservation();

  void Trace(cppgc::Visitor* visitor) const;

  // Null once the collector took it, and after Stop().
  Element* Target() const { return target_.Get(); }
  // The observer no longer observes it, also if it was about to hear of it.
  void Stop() { target_ = nullptr; }
  ResizeObserver& Observer() const { return *observer_; }
  ResizeObserverBoxOptions ObservedBox() const { return observed_box_; }

  // How many elements the target is deep in the flat tree, itself included.
  size_t TargetDepth() const;
  // Whether the target's box has another size than the observer last heard of.
  // It is asked once the layout is up to date, and one that has never been
  // told of has.
  bool ObservationSizeOutOfSync() const;
  void SetObservationSize(const LogicalSize& observation_size);
  // How large the target's box is now, or nothing for an element without one.
  LogicalSize ComputeTargetSize() const;

 private:
  cppgc::WeakMember<Element> target_;
  const cppgc::Member<ResizeObserver> observer_;
  LogicalSize observation_size_ = kIndefiniteLogicalSize;
  const ResizeObserverBoxOptions observed_box_;
};

// Element::ResizeObserverData(): the observations of one element, at most one
// for each observer. They keep their observers.
class ResizeObserverData final
    : public cppgc::GarbageCollected<ResizeObserverData> {
 public:
  ResizeObserverData();
  ~ResizeObserverData();

  void Trace(cppgc::Visitor* visitor) const;

  // The observation of `observer`, or null.
  ResizeObservation* Find(const ResizeObserver& observer) const;
  void Add(ResizeObservation& observation);
  // Stops the observation of `observer`, if there is one.
  void Remove(const ResizeObserver& observer);

 private:
  HeapVector<ResizeObservation> observations_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESIZE_OBSERVATION_H_
