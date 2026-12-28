// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// The ResizeObservers that a window's scripts made, which each frame of the
// window asks for the elements they have to be told of: first of those of the
// least depth, and after another layout only of deeper ones, so that a callback
// which resizes what it observes cannot go on for ever within a frame.
//
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_controller.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_controller.cc

#ifndef MITTO_DOM_RESIZE_OBSERVER_CONTROLLER_H_
#define MITTO_DOM_RESIZE_OBSERVER_CONTROLLER_H_

#include <stddef.h>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ResizeObserver;
class Window;

class ResizeObserverController final
    : public cppgc::GarbageCollected<ResizeObserverController> {
 public:
  // Deeper than any element that an observer is told of.
  static constexpr size_t kDepthBottom = 4096;

  ResizeObserverController();
  ~ResizeObserverController();

  void Trace(cppgc::Visitor* visitor) const;

  void AddObserver(ResizeObserver& observer);
  void AddObserverBeforeOthers(ResizeObserver& observer);

  // Brings the boxes of every observed element up to date, as Blink has those
  // of all frames before the first of them runs Notify(). A callback of one
  // frame that resizes what another observes so counts for the next round.
  void UpdateLayoutOfTargets();
  // LocalFrameView::NotifyResizeObservers(), for the frame of `window`, whose
  // controller this is, once its boxes are up to date: tells the observers of
  // the least deep targets, and once there are only targets that a callback of
  // this frame resized and that are no deeper than those it was told of, fires
  // the error of the loop instead, which leaves them to the next frame. It runs
  // script, after which it says that the frame has to be laid out again.
  bool Notify(Window& window);
  // LocalFrameView::ClearResizeObserverLimit(), once the frame is done.
  void ClearLimit();

 private:
  // Has each observer note the targets to tell of that are deeper than those of
  // the last call since ClearLimit(). Gives the depth of the shallowest, or
  // kDepthBottom without any.
  size_t GatherObservations();
  // Whether the last GatherObservations() left out any.
  bool SkippedObservations() const;
  // Calls each observer that noted a target. It runs script.
  void DeliverObservations();
  void ClearObservations();

  // In the order they were made, after those that no page made. Weak: a page,
  // an observed element or the document holds each.
  WeakHeapVector<ResizeObserver> observers_;
  size_t min_depth_ = 0;
  bool loop_limit_error_dispatched_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESIZE_OBSERVER_CONTROLLER_H_
