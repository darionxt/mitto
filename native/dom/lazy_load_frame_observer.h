// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Waits for the element of a lazy frame to come near the page's viewport, as
// far as Chrome has frames wait on the connection that the Page's Machine has,
// and then navigates the frame. An element without a box never comes near it.
//
// Upstream: third_party/blink/renderer/core/html/lazy_load_frame_observer.h
// Upstream: third_party/blink/renderer/core/html/lazy_load_frame_observer.cc
// Upstream: third_party/blink/renderer/core/frame/settings.json5

#ifndef MITTO_DOM_LAZY_LOAD_FRAME_OBSERVER_H_
#define MITTO_DOM_LAZY_LOAD_FRAME_OBSERVER_H_

#include <memory>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

class GURL;

namespace mitto {

enum class FetchReferrerPolicy;
class HTMLFrameOwnerElement;
class IntersectionObserver;
class IntersectionObserverEntry;

class LazyLoadFrameObserver final
    : public cppgc::GarbageCollected<LazyLoadFrameObserver> {
 public:
  explicit LazyLoadFrameObserver(HTMLFrameOwnerElement& element);
  LazyLoadFrameObserver(const LazyLoadFrameObserver&) = delete;
  LazyLoadFrameObserver& operator=(const LazyLoadFrameObserver&) = delete;
  ~LazyLoadFrameObserver();

  void Trace(cppgc::Visitor* visitor) const;

  // The navigation of the element's frame to `url` waits. It takes the place of
  // the frame's entry for `replace_current_item`.
  void DeferLoadUntilNearViewport(const GURL& url,
                                  FetchReferrerPolicy referrer_policy,
                                  bool replace_current_item);
  bool IsLazyLoadPending() const { return !!lazy_load_intersection_observer_; }
  void CancelPendingLazyLoad();

  // The navigation that waits starts, for which the document that the frame
  // shows may run its script.
  void LoadImmediately();

 private:
  struct LazyLoadRequestInfo;

  void LoadIfNearViewport(const HeapVector<IntersectionObserverEntry>& entries);

  const cppgc::Member<HTMLFrameOwnerElement> element_;
  // The intersection observer responsible for loading the frame once it's near
  // the viewport. This and the request are only there while a load waits.
  cppgc::Member<IntersectionObserver> lazy_load_intersection_observer_;
  std::unique_ptr<LazyLoadRequestInfo> lazy_load_request_info_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LAZY_LOAD_FRAME_OBSERVER_H_
