// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observer.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>
#include <string_view>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_resize_observer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/resize_observation.h"
#include "mitto/dom/resize_observer_controller.h"
#include "mitto/dom/resize_observer_entry.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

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
                                                   OnResize on_resize) {
  auto* const observer =
      bindings::MakeGarbageCollected<ResizeObserver>(std::move(on_resize));
  window.EnsureResizeObserverController().AddObserverBeforeOthers(*observer);
  return observer;
}

ResizeObserver::ResizeObserver(v8::Local<v8::Function> callback)
    : callback_(v8::Isolate::GetCurrent(), callback),
      realms_(v8::Isolate::GetCurrent(), callback) {}

ResizeObserver::ResizeObserver(OnResize on_resize)
    : on_resize_(std::move(on_resize)) {}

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
  target.GetDocument().RequestLayoutInFrame(LayoutReason::kResizeObservers);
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
  std::vector<cppgc::Persistent<ResizeObserverEntry>> entries;
  for (ResizeObservation* const observation : active_observations_.ToVector()) {
    // The target may be gone, or its document's window, when that is another
    // than the observer's.
    Element* const target = observation->Target();
    if (!target || !target->ContextOfTarget()) {
      continue;
    }
    observation->SetObservationSize(observation->ComputeTargetSize());
    if (on_resize_) {
      on_resize_.Run(*target);
      continue;
    }
    entries.emplace_back(
        bindings::MakeGarbageCollected<ResizeObserverEntry>(*target));
  }
  if (!entries.empty()) {
    InvokeCallback(entries);
  }
  ClearObservations();
}

void ResizeObserver::InvokeCallback(
    const std::vector<cppgc::Persistent<ResizeObserverEntry>>& entries) {
  if (!realms_.IsRunnable()) {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Function> callback = callback_.Get(isolate);
  v8::Local<v8::Context> context;
  if (!callback->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  std::vector<v8::Local<v8::Value>> wrappers;
  wrappers.reserve(entries.size());
  for (const cppgc::Persistent<ResizeObserverEntry>& entry : entries) {
    wrappers.push_back(entry->ToV8(isolate));
  }
  const v8::Local<v8::Value> receiver = ToV8(isolate);
  v8::Local<v8::Value> arguments[] = {
      v8::Array::New(isolate, wrappers.data(), wrappers.size()), receiver};
  // CallbackInvokeHelper backs up the incumbent realm that gave the callback,
  // around the microtasks that it runs once it returns.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (v8::Local<v8::Context> incumbent_context;
      ExecutionContext::V8ContextOf(isolate, realms_.incumbent())
          .ToLocal(&incumbent_context)) {
    incumbent_scope.emplace(incumbent_context);
  }
  // The TryCatch is outside the microtasks, as Blink's InvokeAndReportException
  // is outside the scope that V8ScriptRunner::CallFunction() runs them from.
  const v8::TryCatch try_catch(isolate);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  if (callback->Call(context, receiver, std::size(arguments), arguments)
          .IsEmpty() &&
      try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportExceptionInCallbackRealm(isolate, callback, try_catch);
  }
}

void ResizeObserver::ClearObservations() {
  active_observations_.clear();
  skipped_observations_ = false;
}

}  // namespace mitto
