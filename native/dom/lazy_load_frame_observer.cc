// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/lazy_load_frame_observer.h"

#include <limits>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/intersection_observer.h"
#include "mitto/dom/intersection_observer_entry.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/page_messages.h"
#include "mitto/style/length.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// Blink's lazyLoadingFrameMarginPx settings, of the types that a Machine can
// have.
int GetLazyLoadingFrameMarginPx(const Window& window) {
  const std::string& type = window.Start().effective_type;
  if (type == "slow-2g") {
    return 8000;
  }
  if (type == "2g") {
    return 6000;
  }
  if (type == "3g") {
    return 3500;
  }
  return 2500;
}

}  // namespace

struct LazyLoadFrameObserver::LazyLoadRequestInfo {
  GURL url;
  FetchReferrerPolicy referrer_policy;
  bool replace_current_item;
};

LazyLoadFrameObserver::LazyLoadFrameObserver(HTMLFrameOwnerElement& element)
    : element_(&element) {}

LazyLoadFrameObserver::~LazyLoadFrameObserver() = default;

void LazyLoadFrameObserver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  visitor->Trace(lazy_load_intersection_observer_);
}

void LazyLoadFrameObserver::DeferLoadUntilNearViewport(
    const GURL& url,
    FetchReferrerPolicy referrer_policy,
    bool replace_current_item) {
  CHECK(!lazy_load_intersection_observer_);
  CHECK(!lazy_load_request_info_);
  lazy_load_request_info_ = std::make_unique<LazyLoadRequestInfo>(
      url, referrer_policy, replace_current_item);

  const Document& document = element_->GetDocument();
  const Length margin =
      Length::Fixed(GetLazyLoadingFrameMarginPx(*document.DefaultView()));
  IntersectionObserver::Params params;
  params.scroll_margin = {margin, margin, margin, margin};
  params.thresholds = {std::numeric_limits<float>::min()};
  lazy_load_intersection_observer_ = IntersectionObserver::Create(
      document,
      base::BindRepeating(
          [](const cppgc::WeakPersistent<LazyLoadFrameObserver>& observer,
             const HeapVector<IntersectionObserverEntry>& entries) {
            if (observer) {
              observer->LoadIfNearViewport(entries);
            }
          },
          cppgc::WeakPersistent<LazyLoadFrameObserver>(this)),
      std::move(params));
  lazy_load_intersection_observer_->Observe(*element_);
}

void LazyLoadFrameObserver::CancelPendingLazyLoad() {
  lazy_load_request_info_.reset();

  if (!lazy_load_intersection_observer_) {
    return;
  }
  lazy_load_intersection_observer_->Disconnect();
  lazy_load_intersection_observer_ = nullptr;
}

void LazyLoadFrameObserver::LoadIfNearViewport(
    const HeapVector<IntersectionObserverEntry>& entries) {
  // Another observer's frame may have ended the wait since.
  if (IsLazyLoadPending() && entries.back()->IsIntersecting()) {
    // A frame's steps are in no context, and a navigation goes from one.
    RunInWindowContext(element_->GetDocument().DefaultView(),
                       [this] { LoadImmediately(); });
  }
}

void LazyLoadFrameObserver::LoadImmediately() {
  CHECK(IsLazyLoadPending());
  const std::unique_ptr<LazyLoadRequestInfo> request =
      std::move(lazy_load_request_info_);
  CancelPendingLazyLoad();

  // Its frame stays the one it waited in, as the element's disconnect cancels
  // the wait. It has none once a frame around it has gone.
  if (Frame* const frame = element_->ContentFrame()) {
    frame->NavigateFromOwner(request->url, request->referrer_policy,
                             request->replace_current_item);
  }
}

}  // namespace mitto
