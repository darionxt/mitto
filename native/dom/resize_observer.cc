// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observer.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_resize_observer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/observer_callback.h"
#include "mitto/dom/resize_observation.h"
#include "mitto/dom/resize_observer_controller.h"
#include "mitto/dom/resize_observer_entry.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// ResizeObserver::V8EnumToBoxOptions().
ResizeObserverBoxOptions ToBoxOptions(std::u16string_view box) {
  if (box == u"border-box") {
    return ResizeObserverBoxOptions::kBorderBox;
  }
  if (box == u"content-box") {
    return ResizeObserverBoxOptions::kContentBox;
  }
  if (box == u"device-pixel-content-box") {
    return ResizeObserverBoxOptions::kDevicePixelContentBox;
  }
  NOTREACHED();
}

}  // namespace

// static
ResizeObserver* ResizeObserver::Create(v8::Local<v8::Function> callback) {
  Window& window = Window::Current();
  auto* const observer =
      bindings::MakeGarbageCollected<ResizeObserver>(callback);
  window.EnsureResizeObserverController().AddObserver(*observer);
  return observer;
}

// static
ResizeObserver* ResizeObserver::CreateBeforeOthers(Window& window,
                                                   OnResize on_resize,
                                                   InlineBoxes inline_boxes) {
  auto* const observer = bindings::MakeGarbageCollected<ResizeObserver>(
      std::move(on_resize), inline_boxes);
  window.EnsureResizeObserverController().AddObserverBeforeOthers(*observer);
  return observer;
}

ResizeObserver::ResizeObserver(v8::Local<v8::Function> callback)
    : callback_(v8::Isolate::GetCurrent(), callback),
      realms_(v8::Isolate::GetCurrent(), callback) {}

ResizeObserver::ResizeObserver(OnResize on_resize, InlineBoxes inline_boxes)
    : on_resize_(std::move(on_resize)), inline_boxes_(inline_boxes) {}

ResizeObserver::~ResizeObserver() = default;

const bindings::WrapperTypeInfo* ResizeObserver::GetWrapperTypeInfo() const {
  return &bindings::V8ResizeObserver::kWrapperTypeInfo;
}

void ResizeObserver::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(callback_);
  observations_.Trace(visitor);
  active_observations_.Trace(visitor);
}

void ResizeObserver::Observe(Element* target,
                             const bindings::ResizeObserverOptions& options) {
  ObserveInternal(*target, ToBoxOptions(options.box));
}

void ResizeObserver::Observe(Element* target) {
  ObserveInternal(*target, ResizeObserverBoxOptions::kContentBox);
}

void ResizeObserver::ObserveInternal(Element& target,
                                     ResizeObserverBoxOptions box_option) {
  ResizeObserverData& data = target.EnsureResizeObserverData();
  if (const ResizeObservation* const observation = data.Find(*this)) {
    if (observation->ObservedBox() == box_option) {
      return;
    }
    // One of another box takes its place, at the end.
    // https://drafts.csswg.org/resize-observer/#dom-resizeobserver-observe
    data.Remove(*this);
  }
  auto* const observation = bindings::MakeGarbageCollected<ResizeObservation>(
      target, *this, box_option);
  observations_.push_back(observation);
  data.Add(*observation);
  target.GetDocument().RequestLayoutForObserver(LayoutReason::kResizeObservers);
}

void ResizeObserver::Unobserve(Element* target) {
  if (ResizeObserverData* const data = target->GetResizeObserverData()) {
    data->Remove(*this);
  }
}

void ResizeObserver::Disconnect() {
  for (size_t i = 0; i < observations_.size(); ++i) {
    const ResizeObservation* const observation = observations_[i];
    Element* const target = observation ? observation->Target() : nullptr;
    if (target) {
      target->EnsureResizeObserverData().Remove(*this);
    }
  }
  observations_.clear();
  ClearObservations();
}

// Neither this nor GatherObservations() runs script, so only the collector can
// change the list meanwhile, which leaves the places of what it takes empty.
void ResizeObserver::UpdateLayoutOfTargets() {
  observations_.EraseIf([](const ResizeObservation* observation) {
    return !observation || !observation->Target();
  });
  const Document* last_document = nullptr;
  for (size_t i = 0; i < observations_.size(); ++i) {
    const ResizeObservation* const observation = observations_[i];
    Element* const target = observation ? observation->Target() : nullptr;
    if (target && &target->GetDocument() != last_document) {
      Document& document = target->GetDocument();
      document.UpdateLayoutForResizeObservers();
      last_document = &document;
    }
  }
}

size_t ResizeObserver::GatherObservations(size_t deeper_than) {
  DCHECK(active_observations_.empty());
  size_t min_observed_depth = ResizeObserverController::kDepthBottom;
  for (size_t i = 0; i < observations_.size(); ++i) {
    ResizeObservation* const observation = observations_[i];
    if (!observation || !observation->Target() ||
        !observation->ObservationSizeOutOfSync()) {
      continue;
    }
    const size_t depth = observation->TargetDepth();
    if (depth > deeper_than) {
      active_observations_.push_back(observation);
      min_observed_depth = std::min(min_observed_depth, depth);
    } else {
      skipped_observations_ = true;
    }
  }
  return min_observed_depth;
}

void ResizeObserver::DeliverObservations() {
  if (active_observations_.empty()) {
    return;
  }
  // A buffer on the heap holds the entries until their wrappers do.
  HeapValueVector<cppgc::Member<ResizeObserverEntry>> entries;
  for (ResizeObservation* const observation : active_observations_.ToVector()) {
    // The target may be gone, or its document's window, when that is another
    // than the observer's.
    Element* const target = observation->Target();
    if (!target || !target->ContextOfTarget()) {
      continue;
    }
    const LogicalSize size = observation->ComputeTargetSize();
    observation->SetObservationSize(size);
    if (on_resize_) {
      on_resize_.Run(*target, size);
      continue;
    }
    entries.push_back(
        bindings::MakeGarbageCollected<ResizeObserverEntry>(*target));
  }
  if (!entries.empty()) {
    InvokeObserverCallback(
        callback_, realms_,
        std::vector<bindings::ScriptWrappable*>(entries.begin(), entries.end()),
        *this);
  }
  ClearObservations();
}

void ResizeObserver::ClearObservations() {
  active_observations_.clear();
  skipped_observations_ = false;
}

}  // namespace mitto
