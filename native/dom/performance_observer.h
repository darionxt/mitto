// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Performance Timeline's PerformanceObserver, as Blink keeps one: an observer
// of a window's or a dedicated worker's `performance`, which hands its
// callback the new entries of the types it observes from a task of the
// performance timeline task source, with its static supportedEntryTypes,
// which follow the Page's features as Blink's do.
//
// Upstream: third_party/blink/renderer/core/timing/performance_observer.cc

#ifndef MITTO_DOM_PERFORMANCE_OBSERVER_H_
#define MITTO_DOM_PERFORMANCE_OBSERVER_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Performance;
class PerformanceEntry;

class PerformanceObserver final : public bindings::ScriptWrappable {
 public:
  // How long an event takes, in milliseconds, that an observer hears of which
  // does not say how long, and that the timeline keeps.
  static constexpr double kDefaultDurationThreshold = 104;

  // An observer of the current context's `performance`, whose callback a
  // page gave.
  static PerformanceObserver* Create(v8::Local<v8::Function> callback);
  // Blink's supportedEntryTypeMask(): the kinds of entry that observers of
  // the current context can observe.
  static uint32_t SupportedEntryTypeMask();

  PerformanceObserver(ExecutionContext* execution_context,
                      Performance* performance,
                      v8::Local<v8::Function> callback);
  ~PerformanceObserver() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void Observe(const bindings::PerformanceObserverInit& options,
               bindings::ExceptionState& exception_state);
  void Disconnect();
  std::vector<PerformanceEntry*> TakeRecords();
  static v8::Local<v8::Value> SupportedEntryTypes();

  // What its Performance calls.
  //
  // The kinds of entry that it observes.
  uint32_t FilterOptions() const { return filter_options_; }
  // Whether its next callback gets droppedEntriesCount: the first after each
  // observe().
  bool RequiresDroppedEntries() const { return requires_dropped_entries_; }
  // Whether it takes `entry`, of a kind that it observes.
  bool CanObserve(const PerformanceEntry& entry) const;
  void EnqueuePerformanceEntry(PerformanceEntry& entry);
  // Hands the callback the entries that came since the last, if any, with
  // `dropped_entries_count` if it has a value.
  void Deliver(std::optional<uint64_t> dropped_entries_count);
  // Its execution context while it has one: null once that has gone.
  ExecutionContext* GetExecutionContext() const;
  // Whether it waits for its Performance's next delivery, which takes it
  // once, as Blink's set of active observers holds it.
  bool IsActive() const { return is_active_; }
  void SetActive(bool active) { is_active_ = active; }

 private:
  // Which form of observe() it took first, which it keeps.
  enum class Type { kUnknown, kEntryTypesObserver, kTypeObserver };

  v8::TracedReference<v8::Function> callback_;
  // The callback's realm and the incumbent realm that gave it, which it runs
  // only while those have their contexts, held weakly, so that an observer
  // that a removed frame made keeps no window of it alive.
  const CallbackRealms realms_;
  // Weak, as Blink's lifecycle observer holds it.
  const cppgc::WeakMember<ExecutionContext> context_;
  // Weak, as Blink's, so that an observer that outlives its window keeps
  // neither the timeline nor the window alive.
  const cppgc::WeakMember<Performance> performance_;
  HeapVector<PerformanceEntry> entries_;
  // What the last takeRecords() took, until the observer is next used.
  HeapVector<PerformanceEntry> taken_entries_;
  uint32_t filter_options_ = 0;
  Type type_ = Type::kUnknown;
  // Of the entries of events, those that take at least this long.
  double duration_threshold_ = kDefaultDurationThreshold;
  bool is_registered_ = false;
  bool requires_dropped_entries_ = false;
  bool is_active_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_OBSERVER_H_
