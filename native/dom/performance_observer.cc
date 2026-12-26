// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/performance_observer.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_performance_observer.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/dom/performance_observer_entry_list.h"
#include "mitto/dom/script_values.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

// The kinds that supportedEntryTypes() names, in its alphabetical order.
constexpr std::pair<PerformanceEntry::Kind, std::u16string_view>
    kSupportedEntryTypeNames[] = {
        {PerformanceEntry::kBackForwardCacheRestoration,
         u"back-forward-cache-restoration"},
        {PerformanceEntry::kContainer, u"container"},
        {PerformanceEntry::kElement, u"element"},
        {PerformanceEntry::kEvent, u"event"},
        {PerformanceEntry::kFirstInput, u"first-input"},
        {PerformanceEntry::kInteractionContentfulPaint,
         u"interaction-contentful-paint"},
        {PerformanceEntry::kLargestContentfulPaint,
         u"largest-contentful-paint"},
        {PerformanceEntry::kLayoutShift, u"layout-shift"},
        {PerformanceEntry::kLongAnimationFrame, u"long-animation-frame"},
        {PerformanceEntry::kLongTask, u"longtask"},
        {PerformanceEntry::kMark, u"mark"},
        {PerformanceEntry::kMeasure, u"measure"},
        {PerformanceEntry::kNavigation, u"navigation"},
        {PerformanceEntry::kPaint, u"paint"},
        {PerformanceEntry::kResource, u"resource"},
        {PerformanceEntry::kScroll, u"scroll"},
        {PerformanceEntry::kSoftNavigation, u"soft-navigation"},
        {PerformanceEntry::kVisibilityState, u"visibility-state"},
};

std::string UnsupportedEntryTypeMessage(const std::u16string& entry_type) {
  return base::StrCat({"The entry type '", base::UTF16ToUTF8(entry_type),
                       "' does not exist or isn't supported."});
}

}  // namespace

// static
PerformanceObserver* PerformanceObserver::Create(
    v8::Local<v8::Function> callback) {
  // Bound to the `performance` of the current realm's window or worker.
  ExecutionContext& execution_context = ExecutionContext::Current();
  return bindings::MakeGarbageCollected<PerformanceObserver>(
      &execution_context, execution_context.Performance(), callback);
}

// static
uint32_t PerformanceObserver::SupportedEntryTypeMask() {
  constexpr uint32_t kTypesAlwaysSupported = PerformanceEntry::kMark |
                                             PerformanceEntry::kMeasure |
                                             PerformanceEntry::kResource;
  constexpr uint32_t kTypesSupportedOnWindow =
      kTypesAlwaysSupported | PerformanceEntry::kElement |
      PerformanceEntry::kEvent | PerformanceEntry::kFirstInput |
      PerformanceEntry::kInteractionContentfulPaint |
      PerformanceEntry::kLargestContentfulPaint |
      PerformanceEntry::kLayoutShift | PerformanceEntry::kLongTask |
      PerformanceEntry::kNavigation | PerformanceEntry::kPaint |
      PerformanceEntry::kSoftNavigation | PerformanceEntry::kVisibilityState;
  const bindings::RuntimeFeatureSet& features =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
  using bindings::RuntimeFeature;
  // A worker of a Page is a dedicated one.
  if (!ExecutionContext::Current().IsWindow()) {
    if (features.IsEnabled(RuntimeFeature::kLongAnimationFrameWorker)) {
      return kTypesAlwaysSupported | PerformanceEntry::kLongAnimationFrame;
    }
    return kTypesAlwaysSupported;
  }
  uint32_t mask =
      kTypesSupportedOnWindow | PerformanceEntry::kLongAnimationFrame;
  if (features.IsEnabled(
          RuntimeFeature::kBackForwardCacheRestorationPerformanceEntry)) {
    mask |= PerformanceEntry::kBackForwardCacheRestoration;
  }
  if (features.IsEnabled(RuntimeFeature::kContainerTiming)) {
    mask |= PerformanceEntry::kContainer;
  }
  if (features.IsEnabled(RuntimeFeature::kScrollPerformanceTiming)) {
    mask |= PerformanceEntry::kScroll;
  }
  return mask;
}

// Blink's supportedEntryTypes(): the types of supportedEntryTypeMask(), in
// alphabetical order.
// static
v8::Local<v8::Value> PerformanceObserver::SupportedEntryTypes() {
  const uint32_t mask = SupportedEntryTypeMask();
  std::vector<std::u16string> types;
  for (const auto& [kind, name] : kSupportedEntryTypeNames) {
    if (mask & kind) {
      types.emplace_back(name);
    }
  }
  return FrozenArrayOfStrings(v8::Isolate::GetCurrent(), types);
}

PerformanceObserver::PerformanceObserver(ExecutionContext* execution_context,
                                         Performance* performance,
                                         v8::Local<v8::Function> callback)
    : callback_(v8::Isolate::GetCurrent(), callback),
      realms_(v8::Isolate::GetCurrent(), callback),
      context_(execution_context),
      performance_(performance) {}

PerformanceObserver::~PerformanceObserver() = default;

const bindings::WrapperTypeInfo* PerformanceObserver::GetWrapperTypeInfo()
    const {
  return &bindings::V8PerformanceObserver::kWrapperTypeInfo;
}

void PerformanceObserver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(callback_);
  visitor->Trace(context_);
  visitor->Trace(performance_);
  entries_.Trace(visitor);
  taken_entries_.Trace(visitor);
  bindings::ScriptWrappable::Trace(visitor);
}

ExecutionContext* PerformanceObserver::GetExecutionContext() const {
  ExecutionContext* const context = context_.Get();
  return context && context->HasContext() ? context : nullptr;
}

void PerformanceObserver::Observe(const bindings::PerformanceObserverInit& init,
                                  bindings::ExceptionState& exception_state) {
  // Blink's observe(), with its messages. Its warnings go to the observer's
  // console while it has its context.
  Performance* const performance = performance_.Get();
  if (!performance) {
    exception_state.ThrowTypeError(
        "Window/worker may be destroyed? Performance target is invalid.");
    return;
  }
  const auto warn = [this](const std::string& message) {
    if (ExecutionContext* const context = GetExecutionContext()) {
      context->AddConsoleMessage(ConsoleLevel::kWarning, message);
    }
  };
  taken_entries_.clear();
  const uint32_t supported_types = SupportedEntryTypeMask();
  bool is_buffered = false;
  if (init.entry_types) {
    if (init.type) {
      exception_state.ThrowTypeError(
          "An observe() call must not include both entryTypes and type "
          "arguments.");
      return;
    }
    if (type_ == Type::kTypeObserver) {
      exception_state.ThrowDOMException(
          "InvalidModificationError",
          "This PerformanceObserver has performed observe({type:...}, "
          "therefore it cannot perform observe({entryTypes:...})");
      return;
    }
    type_ = Type::kEntryTypesObserver;
    uint32_t entry_types = PerformanceEntry::kInvalid;
    for (const std::u16string& entry_type : *init.entry_types) {
      const PerformanceEntry::Kind kind = PerformanceEntry::ToKind(entry_type);
      if (!(supported_types & kind)) {
        warn(UnsupportedEntryTypeMessage(entry_type));
      } else {
        entry_types |= kind;
      }
    }
    if (entry_types == PerformanceEntry::kInvalid) {
      return;
    }
    if (init.buffered || init.duration_threshold) {
      warn(
          "The PerformanceObserver does not support buffered flag with the "
          "entryTypes argument.");
    }
    filter_options_ = entry_types;
  } else {
    if (!init.type) {
      exception_state.ThrowTypeError(
          "An observe() call must include either entryTypes or type "
          "arguments.");
      return;
    }
    if (type_ == Type::kEntryTypesObserver) {
      exception_state.ThrowDOMException(
          "InvalidModificationError",
          "This observer has performed observe({entryTypes:...}, therefore it "
          "cannot perform observe({type:...})");
      return;
    }
    type_ = Type::kTypeObserver;
    const PerformanceEntry::Kind kind = PerformanceEntry::ToKind(*init.type);
    if (!(supported_types & kind)) {
      warn(UnsupportedEntryTypeMessage(*init.type));
      return;
    }
    if (init.buffered) {
      // The buffered entries of the type join those that wait, all sorted
      // with std::sort, as Blink sorts them, in place, so that the list
      // holds each throughout.
      for (PerformanceEntry* const entry :
           performance->GetBufferedEntriesByType(kind)) {
        entries_.push_back(entry);
      }
      std::vector<PerformanceEntry*> entries = entries_.ToStdVector();
      std::sort(entries.begin(), entries.end(),
                PerformanceEntry::StartTimeCompareLessThan);
      for (size_t index = 0; index < entries.size(); ++index) {
        entries_.set(index, entries[index]);
      }
      is_buffered = true;
    }
    if (kind == PerformanceEntry::kEvent && init.duration_threshold) {
      duration_threshold_ = std::max(16.0, *init.duration_threshold);
    }
    filter_options_ |= kind;
  }
  requires_dropped_entries_ = true;
  if (is_registered_) {
    performance->UpdatePerformanceObserverFilterOptions();
  } else {
    performance->RegisterPerformanceObserver(*this);
  }
  is_registered_ = true;
  if (is_buffered) {
    performance->ActivateObserver(*this);
  }
}

void PerformanceObserver::Disconnect() {
  taken_entries_.clear();
  entries_.clear();
  if (Performance* const performance = performance_.Get()) {
    performance->UnregisterPerformanceObserver(*this);
  }
  is_registered_ = false;
  filter_options_ = PerformanceEntry::kInvalid;
}

std::vector<PerformanceEntry*> PerformanceObserver::TakeRecords() {
  // The bindings make the entries' wrappers once this returns, which can run
  // the collector, so the entries stay traced until the observer is next
  // used, by which time their wrappers hold them.
  taken_entries_.clear();
  for (PerformanceEntry* const entry : entries_.ToVector()) {
    taken_entries_.push_back(entry);
  }
  entries_.clear();
  return taken_entries_.ToStdVector();
}

bool PerformanceObserver::CanObserve(const PerformanceEntry& entry) const {
  if (entry.GetKind() != PerformanceEntry::kEvent) {
    return true;
  }
  return entry.Duration() >= duration_threshold_;
}

void PerformanceObserver::EnqueuePerformanceEntry(PerformanceEntry& entry) {
  taken_entries_.clear();
  entries_.push_back(&entry);
  if (Performance* const performance = performance_.Get()) {
    performance->ActivateObserver(*this);
  }
}

void PerformanceObserver::Deliver(
    std::optional<uint64_t> dropped_entries_count) {
  taken_entries_.clear();
  if (!GetExecutionContext() || entries_.empty()) {
    return;
  }
  // The entries go to the list before the observer lets them go, and the
  // list stays held while its wrapper is made, which can run the collector.
  const cppgc::Persistent<PerformanceObserverEntryList> entry_list =
      bindings::MakeGarbageCollected<PerformanceObserverEntryList>(
          entries_.ToStdVector());
  entries_.clear();
  requires_dropped_entries_ = false;

  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Function> callback = callback_.Get(isolate);
  v8::Local<v8::Context> context;
  if (!callback->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  // InvokeAndReportException(): a callback of a realm, or given by one,
  // whose context has gone runs nothing, and its entries are lost, as Blink
  // swaps them out before it.
  if (!realms_.IsRunnable()) {
    return;
  }
  // The callback with the list, the observer and its options, whose
  // droppedEntriesCount comes only when it has a value, and the observer as
  // `this`; what it throws is reported.
  const v8::Local<v8::Object> options = v8::Object::New(isolate);
  if (dropped_entries_count &&
      options
          ->CreateDataProperty(
              context,
              v8::String::NewFromUtf8Literal(isolate, "droppedEntriesCount"),
              v8::Number::New(isolate,
                              static_cast<double>(*dropped_entries_count)))
          .IsNothing()) {
    return;
  }
  const v8::Local<v8::Value> receiver = ToV8(isolate);
  v8::Local<v8::Value> arguments[] = {entry_list->ToV8(isolate), receiver,
                                      options};
  // CallbackInvokeHelper backs up the incumbent realm that gave the callback,
  // around the microtasks that it runs once it returns, as a timer does.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (v8::Local<v8::Context> incumbent_context;
      ExecutionContext::V8ContextOf(isolate, realms_.incumbent())
          .ToLocal(&incumbent_context)) {
    incumbent_scope.emplace(incumbent_context);
  }
  // The TryCatch is outside the microtasks, as Blink's InvokeAndReportException
  // is outside the scope that V8ScriptRunner::CallFunction() runs them from: a
  // termination that it holds keeps the callback's microtasks for the next
  // checkpoint, which the next observer's callback runs before.
  const v8::TryCatch try_catch(isolate);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  if (callback->Call(context, receiver, std::size(arguments), arguments)
          .IsEmpty() &&
      try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportExceptionInCallbackRealm(isolate, callback, try_catch);
  }
}

}  // namespace mitto
