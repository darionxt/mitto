// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An element that an IntersectionObserver observes, and which threshold it was
// at when the observer last heard of it.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observation.h
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observation.cc

#ifndef MITTO_DOM_INTERSECTION_OBSERVATION_H_
#define MITTO_DOM_INTERSECTION_OBSERVATION_H_

#include <stddef.h>

#include <optional>

#include "base/containers/enum_set.h"
#include "base/time/time.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputeIntersectionsContext;
class Element;
class IntersectionGeometry;
class IntersectionObserver;
class IntersectionObserverController;
class IntersectionObserverEntry;
class Node;

class IntersectionObservation final
    : public cppgc::GarbageCollected<IntersectionObservation> {
 public:
  enum class ComputeFlag {
    kMinValue,
    // The target's frame may know the bounds of the implicit root, which is
    // the viewport of the outermost document, and may give it a margin.
    kReportImplicitRootBounds = kMinValue,
    // Something has changed that can matter to an observer with a root, and to
    // one without.
    kExplicitRootObserversNeedUpdate,
    kImplicitRootObserversNeedUpdate,
    kMaxValue = kImplicitRootObserversNeedUpdate,
  };
  using enum ComputeFlag;
  using ComputeFlags = base::EnumSet<ComputeFlag>;

  // `root_or_target` is the root of `observer`, or `target` where that is the
  // window.
  IntersectionObservation(IntersectionObserver& observer,
                          const Node& root_or_target,
                          Element& target);
  ~IntersectionObservation();

  void Trace(cppgc::Visitor* visitor) const;

  // Null once Disconnect() has ended it, or the collector has taken the root.
  IntersectionObserver* Observer() const { return observer_.value.Get(); }
  // Null too once the collector has taken it.
  Element* Target() const { return target_.Get(); }

  // Works out how much of the target shows, if that may have changed, and makes
  // an entry if it is at another threshold now, or visible or not any more.
  void ComputeIntersection(ComputeFlags flags,
                           ComputeIntersectionsContext& context);
  // Moves the entries that the observer has not heard of to the end of
  // `entries`.
  void TakeRecords(HeapVector<IntersectionObserverEntry>& entries);
  void Disconnect();

  // The controller that has it in its list, if any does.
  const IntersectionObserverController* Tracker() const {
    return tracker_.Get();
  }
  void SetTracker(const IntersectionObserverController* tracker) {
    tracker_ = tracker;
  }

 private:
  // Whether the observer has a root and a window still.
  bool CanCompute() const;
  // Whether it last ran less than the observer's delay ago, in which case it
  // asks `context` for another run.
  bool MaybeDelayAndReschedule(ComputeIntersectionsContext& context) const;
  void ProcessIntersectionGeometry(const IntersectionGeometry& geometry,
                                   bool reports_root_bounds,
                                   ComputeIntersectionsContext& context);

  // The observer, for as long as its root lives, or the target where the root
  // is the window: one whose root has gone never calls back, so the target
  // doesn't hold it. Blink ends its observations then.
  cppgc::EphemeronPair<const Node, IntersectionObserver> observer_;
  cppgc::WeakMember<Element> target_;
  cppgc::WeakMember<const IntersectionObserverController> tracker_;
  HeapVector<IntersectionObserverEntry> entries_;
  base::TimeTicks last_run_time_;
  // How many of the thresholds the target had reached, or nullopt before the
  // first run.
  std::optional<size_t> last_threshold_index_;
  // Whether it was visible then, for an observer that tracks it.
  bool last_is_visible_ = false;
  // It stays until an update that a flag asked for, or the first, is done.
  bool needs_update_ = true;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTERSECTION_OBSERVATION_H_
