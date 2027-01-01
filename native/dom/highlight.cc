// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight.h

#include "mitto/dom/highlight.h"

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_highlight.h"
#include "mitto/dom/abstract_range.h"

namespace mitto {

class Highlight::Entry final : public cppgc::GarbageCollected<Entry> {
 public:
  explicit Entry(AbstractRange* range) : range(range) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(range);
    visitor->Trace(previous);
    visitor->Trace(next);
  }

  const cppgc::Member<AbstractRange> range;
  cppgc::Member<Entry> previous;
  cppgc::Member<Entry> next;
};

class Highlight::IterationSource final : public bindings::PairIterationSource {
 public:
  IterationSource(Highlight& highlight, LiveCollectionIterator<Entry>* iterator)
      : highlight_(&highlight), iterator_(iterator) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(highlight_);
    visitor->Trace(iterator_);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    Entry* const entry =
        iterator_->AdvanceAndGetNext(highlight_->entries_.head());
    if (!entry) {
      return false;
    }
    // A setlike's item is its own key.
    const v8::Local<v8::Value> item =
        bindings::ToV8(isolate, entry->range.Get());
    *key = item;
    *value = item;
    return true;
  }

 private:
  const cppgc::Member<Highlight> highlight_;
  const cppgc::Member<LiveCollectionIterator<Entry>> iterator_;
};

// static
Highlight* Highlight::Create(const std::vector<AbstractRange*>& ranges) {
  return bindings::MakeGarbageCollected<Highlight>(ranges);
}

Highlight::Highlight(const std::vector<AbstractRange*>& ranges) {
  // A range given twice is in the set once, at its first place.
  for (AbstractRange* const range : ranges) {
    Add(range);
  }
}

Highlight::~Highlight() = default;

const bindings::WrapperTypeInfo* Highlight::GetWrapperTypeInfo() const {
  return &bindings::V8Highlight::kWrapperTypeInfo;
}

void Highlight::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(entries_);
}

bool Highlight::Has(AbstractRange* range) const {
  return entries_by_range_.contains(range);
}

void Highlight::AddForBinding(AbstractRange* range,
                              bindings::ExceptionState& exception_state) {
  Add(range);
}

bool Highlight::DeleteForBinding(AbstractRange* range) {
  const auto found = entries_by_range_.find(range);
  if (found == entries_by_range_.end()) {
    return false;
  }
  entries_.Remove(found->second);
  entries_by_range_.erase(found);
  return true;
}

void Highlight::ClearForBinding() {
  entries_.Clear();
  entries_by_range_.clear();
}

bindings::PairIterationSource* Highlight::CreateIterationSource() {
  return bindings::MakeGarbageCollected<IterationSource>(
      *this, entries_.CreateIterator());
}

HeapValueVector<cppgc::Member<AbstractRange>> Highlight::GetRanges() const {
  HeapValueVector<cppgc::Member<AbstractRange>> ranges;
  ranges.reserve(entries_.size());
  for (const Entry* entry = entries_.head(); entry; entry = entry->next.Get()) {
    ranges.push_back(entry->range.Get());
  }
  return ranges;
}

void Highlight::Add(AbstractRange* range) {
  if (entries_by_range_.contains(range)) {
    return;
  }
  Entry* const entry = bindings::MakeGarbageCollected<Entry>(range);
  entries_.Append(entry);
  entries_by_range_.emplace(range, entry);
}

}  // namespace mitto
