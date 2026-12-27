// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The IntersectionObservers that have to do with a window's document: those
// whose root is in it, those without a root that observe one of its elements,
// and those that its scripts made and have something to tell. The end of each
// frame of the page asks them for the targets that crossed a threshold.
//
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer_controller.h
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer_controller.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc

#ifndef MITTO_DOM_INTERSECTION_OBSERVER_CONTROLLER_H_
#define MITTO_DOM_INTERSECTION_OBSERVER_CONTROLLER_H_

#include <optional>

#include "base/time/time.h"
#include "mitto/dom/frame_places.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/intersection_geometry.h"
#include "mitto/dom/intersection_observation.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/paint_properties.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class IntersectionObserver;
class Window;

// What the observations of one run share, of every frame.
class ComputeIntersectionsContext {
  CPPGC_STACK_ALLOCATED();

 public:
  ComputeIntersectionsContext();
  ComputeIntersectionsContext(const ComputeIntersectionsContext&) = delete;
  ComputeIntersectionsContext& operator=(const ComputeIntersectionsContext&) =
      delete;
  ~ComputeIntersectionsContext();

  base::TimeTicks GetMonotonicTime() const { return monotonic_time_; }
  // GetMonotonicTime() as performance.now() of the observer's window has it.
  double GetTimeStamp(const IntersectionObserver& observer) const;
  // Nullopt for the first of an observer's targets in a row, which works it
  // out.
  std::optional<IntersectionGeometry::RootGeometry>& GetRootGeometry(
      const IntersectionObserver& observer);
  // The next targets are of another document. The window that is their implicit
  // root may then be another frame's, even with the same observer: Blink has a
  // context for each LocalFrame::LocalFrameRoot().
  void ForgetRootGeometry() { root_geometry_observer_ = nullptr; }
  FramePlaces& GetFramePlaces() { return places_; }

  // An observation whose observer has a delay is due in `delay`.
  void UpdateNextRunDelay(base::TimeDelta delay);
  // When the first of them is due since the last call, or TimeDelta::Max().
  base::TimeDelta GetAndResetNextRunDelay();

 private:
  const base::TimeTicks monotonic_time_ = base::TimeTicks::Now();
  PaintProperties paint_properties_;
  InkOverflow ink_overflow_;
  FramePlaces places_{ink_overflow_, paint_properties_};
  const IntersectionObserver* root_geometry_observer_ = nullptr;
  std::optional<IntersectionGeometry::RootGeometry> root_geometry_;
  base::TimeDelta next_run_delay_ = base::TimeDelta::Max();
};

class IntersectionObserverController final
    : public cppgc::GarbageCollected<IntersectionObserverController> {
 public:
  explicit IntersectionObserverController(Window& window);
  ~IntersectionObserverController();

  void Trace(cppgc::Visitor* visitor) const;

  // LocalFrameView::RunIntersectionObserverSteps(), at the end of a frame of
  // the page whose top-level window `top` is, once the boxes of its documents
  // are up to date. The DOM's own observers hear of their entries at its end,
  // where the documents of frames that they navigate may run their scripts.
  static void RunIntersectionObserverSteps(Window& top);
  // Whether something is observed in `document` or in a document of a frame in
  // it, so that a change needs a frame that lays it out.
  static bool IsTrackingInFramesOf(const Document& document);

  // A next frame is to come that asks the observers whether anything changed or
  // not. It needs the boxes of the documents around the window's too.
  void RequestUpdate();

  // `observer` has a root in the window's document, and observes something.
  void AddTrackedObserver(IntersectionObserver& observer);
  // `observation` is of an element of the window's document. One whose
  // observer has a root is that root's document's to track.
  void AddTrackedObservation(IntersectionObservation& observation);

  // Has a task tell `observer`, which a script of the window made, of its
  // entries, or the end of the frame if it is one of the DOM's own.
  void ScheduleForDelivery(IntersectionObserver& observer);

 private:
  using ComputeFlags = IntersectionObservation::ComputeFlags;

  // LocalFrameView::UpdateViewportIntersectionsForSubtree(), for the frame of
  // `window` and those in it.
  static void UpdateViewportIntersectionsForSubtree(
      Window& window,
      ComputeFlags parent_flags,
      ComputeIntersectionsContext& context);
  // LocalFrameView::DeliverSynchronousIntersectionObservations(): takes the
  // DOM's own observers that have something to hear of, for the frame of
  // `window` and those in it.
  static void TakeSynchronousObservers(
      Window& window,
      HeapValueVector<cppgc::Member<IntersectionObserver>>& observers);

  void ComputeIntersections(ComputeFlags flags,
                            ComputeIntersectionsContext& context);
  // LocalFrame::SetViewportIntersectionFromParent(): whether something else
  // shows of the window's frame than when this was last asked, or something
  // covers it now or no longer does. Never for a frame in the process of the
  // one around it.
  bool HasFrameMoved(FramePlaces& places);
  // LocalFrameView::ScheduleDelayedIntersection().
  void ScheduleDelayedIntersection(base::TimeDelta delay);
  void DeliverNotifications();

  const cppgc::Member<Window> window_;
  // IntersectionObservers with a connected root in the window's document.
  // Weak, as their observations hold them, which their targets hold.
  WeakHeapVector<IntersectionObserver> tracked_explicit_root_observers_;
  // IntersectionObservations with an implicit root and connected target in the
  // window's document.
  WeakHeapVector<IntersectionObservation> tracked_implicit_root_observations_;
  // IntersectionObservers that the window's scripts made, with unsent
  // notifications, and the DOM's own with such.
  HeapVector<IntersectionObserver> pending_intersection_observers_;
  HeapVector<IntersectionObserver> pending_synchronous_observers_;
  // What HasFrameMoved() found last, while observers with a root ask.
  gfx::Rect viewport_intersection_;
  bool is_not_occluded_ = false;
  // When the task of ScheduleDelayedIntersection() runs, or null without one.
  base::TimeTicks delayed_intersection_time_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTERSECTION_OBSERVER_CONTROLLER_H_
