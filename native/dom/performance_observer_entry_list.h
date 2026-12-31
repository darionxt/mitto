// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Performance Timeline's PerformanceObserverEntryList: the entries that a
// PerformanceObserver's callback gets, which each of its getters gives in the
// timeline's order.
//
// Upstream: third_party/blink/renderer/core/timing/performance_observer_entry_list.cc

#ifndef MITTO_DOM_PERFORMANCE_OBSERVER_ENTRY_LIST_H_
#define MITTO_DOM_PERFORMANCE_OBSERVER_ENTRY_LIST_H_

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class PerformanceEntry;

class PerformanceObserverEntryList final : public bindings::ScriptWrappable {
 public:
  explicit PerformanceObserverEntryList(
      const std::vector<PerformanceEntry*>& entries);
  ~PerformanceObserverEntryList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. A type that names no kind of entry gives
  // none.
  HeapValueVector<cppgc::Member<PerformanceEntry>> GetEntries() const;
  HeapValueVector<cppgc::Member<PerformanceEntry>> GetEntriesByType(
      const std::u16string& entry_type) const;
  HeapValueVector<cppgc::Member<PerformanceEntry>> GetEntriesByName(
      const std::u16string& name,
      const std::optional<std::u16string>& entry_type) const;

 private:
  HeapVector<PerformanceEntry> entries_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_OBSERVER_ENTRY_LIST_H_
