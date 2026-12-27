// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Waits for the lazy images and videos of a page to come near its viewport, as
// far as Chrome has them wait on the connection that the Page's Machine has,
// and then has each load. One without a box never comes near it.
//
// Upstream: third_party/blink/renderer/core/html/media/lazy_load_media_observer.h
// Upstream: third_party/blink/renderer/core/html/media/lazy_load_media_observer.cc
// Upstream: third_party/blink/renderer/core/loader/lazy_image_helper.cc
// Upstream: third_party/blink/renderer/core/loader/lazy_media_helper.cc
// Upstream: third_party/blink/renderer/core/frame/settings.json5

#ifndef MITTO_DOM_LAZY_LOAD_MEDIA_OBSERVER_H_
#define MITTO_DOM_LAZY_LOAD_MEDIA_OBSERVER_H_

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class IntersectionObserver;
class IntersectionObserverEntry;

// The top-level document of a page has the only one, for the documents of its
// frames too.
class LazyLoadMediaObserver final
    : public cppgc::GarbageCollected<LazyLoadMediaObserver> {
 public:
  LazyLoadMediaObserver();
  LazyLoadMediaObserver(const LazyLoadMediaObserver&) = delete;
  LazyLoadMediaObserver& operator=(const LazyLoadMediaObserver&) = delete;
  ~LazyLoadMediaObserver();

  void Trace(cppgc::Visitor* visitor) const;

  // StartMonitoring() and StopMonitoring() of LazyImageHelper and
  // LazyMediaHelper: `element`, in a
  // document or not, waits from now on, unless it does already, or no more. Its
  // document has a frame.
  static void StartMonitoring(Element& element);
  static void StopMonitoring(Element& element);

 private:
  void StartMonitoringNearViewport(const Document& root_document,
                                   Element& element);
  void LoadIfNearViewport(const HeapVector<IntersectionObserverEntry>& entries);

  // Null until the first element waits.
  cppgc::Member<IntersectionObserver> lazy_load_intersection_observer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LAZY_LOAD_MEDIA_OBSERVER_H_
