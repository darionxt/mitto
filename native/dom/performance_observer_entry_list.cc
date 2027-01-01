// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/performance_observer_entry_list.h"

#include <algorithm>

#include "mitto/bindings/v8_performance_observer_entry_list.h"
#include "mitto/dom/performance_entry.h"

namespace mitto {
namespace {

// The entries of `entries` for which `keep` is true, sorted by start time with
// std::sort, as Blink sorts them.
template <typename Predicate>
HeapValueVector<cppgc::Member<PerformanceEntry>> SortedEntries(
    const HeapVector<PerformanceEntry>& entries,
    Predicate keep) {
  HeapValueVector<cppgc::Member<PerformanceEntry>> kept = entries.ToVector();
  kept.EraseIf([&keep](PerformanceEntry* entry) { return !keep(*entry); });
  std::sort(kept.begin(), kept.end(),
            PerformanceEntry::StartTimeCompareLessThan);
  return kept;
}

}  // namespace

PerformanceObserverEntryList::PerformanceObserverEntryList(
    const std::vector<PerformanceEntry*>& entries) {
  for (PerformanceEntry* const entry : entries) {
    entries_.push_back(entry);
  }
}

PerformanceObserverEntryList::~PerformanceObserverEntryList() = default;

const bindings::WrapperTypeInfo*
PerformanceObserverEntryList::GetWrapperTypeInfo() const {
  return &bindings::V8PerformanceObserverEntryList::kWrapperTypeInfo;
}

void PerformanceObserverEntryList::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(entries_);
  bindings::ScriptWrappable::Trace(visitor);
}

HeapValueVector<cppgc::Member<PerformanceEntry>>
PerformanceObserverEntryList::GetEntries() const {
  return SortedEntries(entries_, [](const PerformanceEntry&) { return true; });
}

HeapValueVector<cppgc::Member<PerformanceEntry>>
PerformanceObserverEntryList::GetEntriesByType(
    const std::u16string& entry_type) const {
  const PerformanceEntry::Kind kind = PerformanceEntry::ToKind(entry_type);
  if (kind == PerformanceEntry::kInvalid) {
    return {};
  }
  return SortedEntries(entries_, [kind](const PerformanceEntry& entry) {
    return entry.GetKind() == kind;
  });
}

HeapValueVector<cppgc::Member<PerformanceEntry>>
PerformanceObserverEntryList::GetEntriesByName(
    const std::u16string& name,
    const std::optional<std::u16string>& entry_type) const {
  const PerformanceEntry::Kind kind =
      entry_type ? PerformanceEntry::ToKind(*entry_type)
                 : PerformanceEntry::kInvalid;
  if (entry_type && kind == PerformanceEntry::kInvalid) {
    return {};
  }
  return SortedEntries(entries_, [&](const PerformanceEntry& entry) {
    return entry.Name() == name && (!entry_type || entry.GetKind() == kind);
  });
}

}  // namespace mitto
