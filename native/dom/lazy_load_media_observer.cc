// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/lazy_load_media_observer.h"

#include <stddef.h>

#include <limits>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_video_element.h"
#include "mitto/dom/intersection_observer.h"
#include "mitto/dom/intersection_observer_entry.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/page_messages.h"
#include "mitto/style/length.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

Document* GetRootDocumentOrNull(const Element& element) {
  const Window* const window = element.GetDocument().DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  Window* const top = frame ? frame->Top().DomWindow() : nullptr;
  return top && top->HasDocument() ? &top->GetDocument() : nullptr;
}

// Blink's lazyLoadingImageMarginPx settings, of the types that a Machine can
// have.
int GetLazyLoadingMarginPx(const Document& document) {
  const std::string& type = document.DefaultView()->Start().effective_type;
  if (type == "slow-2g") {
    return 8000;
  }
  if (type == "2g") {
    return 6000;
  }
  if (type == "3g") {
    return 2500;
  }
  return 1250;
}

}  // namespace

LazyLoadMediaObserver::LazyLoadMediaObserver() = default;

LazyLoadMediaObserver::~LazyLoadMediaObserver() = default;

void LazyLoadMediaObserver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(lazy_load_intersection_observer_);
}

// static
void LazyLoadMediaObserver::StartMonitoring(Element& element) {
  if (Document* const document = GetRootDocumentOrNull(element)) {
    document->EnsureLazyLoadMediaObserver().StartMonitoringNearViewport(
        *document, element);
  }
}

// static
void LazyLoadMediaObserver::StopMonitoring(Element& element) {
  Document* const document = GetRootDocumentOrNull(element);
  LazyLoadMediaObserver* const observer =
      document ? document->GetLazyLoadMediaObserver() : nullptr;
  if (observer && observer->lazy_load_intersection_observer_) {
    observer->lazy_load_intersection_observer_->Unobserve(element);
  }
}

void LazyLoadMediaObserver::StartMonitoringNearViewport(
    const Document& root_document,
    Element& element) {
  if (!lazy_load_intersection_observer_) {
    const int margin = GetLazyLoadingMarginPx(root_document);
    const Length vertical = Length::Fixed(margin);
    const Length horizontal = Length::Fixed(margin / 2);
    IntersectionObserver::Params params;
    params.scroll_margin = {vertical, horizontal, vertical, horizontal};
    params.thresholds = {std::numeric_limits<float>::min()};
    lazy_load_intersection_observer_ = IntersectionObserver::Create(
        root_document,
        base::BindRepeating(
            [](const cppgc::WeakPersistent<LazyLoadMediaObserver>& observer,
               const HeapVector<IntersectionObserverEntry>& entries) {
              if (observer) {
                observer->LoadIfNearViewport(entries);
              }
            },
            cppgc::WeakPersistent<LazyLoadMediaObserver>(this)),
        std::move(params));
  }

  lazy_load_intersection_observer_->Observe(element);
}

void LazyLoadMediaObserver::LoadIfNearViewport(
    const HeapVector<IntersectionObserverEntry>& entries) {
  for (size_t i = 0; i < entries.size(); ++i) {
    if (!entries[i]->IsIntersecting()) {
      continue;
    }

    Element* const element = entries[i]->Target();
    if (element->HasHTMLTagName(u"img")) {
      // Its microtask runs in the context of its own document's window.
      RunInWindowContext(element->GetDocument().DefaultView(), [element] {
        static_cast<HTMLImageElement&>(*element)
            .LoadDeferredImageFromMicrotask();
      });
    } else if (element->HasHTMLTagName(u"video")) {
      static_cast<HTMLVideoElement&>(*element).LoadDeferredMediaIfNeeded();
    }

    lazy_load_intersection_observer_->Unobserve(*element);
  }
}

}  // namespace mitto
