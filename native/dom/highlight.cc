// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight.h

#include "mitto/dom/highlight.h"

#include <algorithm>

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_highlight.h"
#include "mitto/dom/abstract_range.h"
#include "mitto/dom/live_collection_iterator.h"

namespace mitto {

class Highlight::IterationSource final : public bindings::PairIterationSource {
 public:
  explicit IterationSource(Highlight& highlight) : highlight_(&highlight) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(highlight_);
  }

  LiveCollectionIterator& iterator() { return iterator_; }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    AbstractRange* const range =
        iterator_.AdvanceAndGetNext(highlight_->ranges_);
    if (!range) {
      return false;
    }
    // A setlike's item is its own key.
    const v8::Local<v8::Value> item = bindings::ToV8(isolate, range);
    *key = item;
    *value = item;
    return true;
  }

 private:
  const cppgc::Member<Highlight> highlight_;
  LiveCollectionIterator iterator_;
};

// static
Highlight* Highlight::Create(const std::vector<AbstractRange*>& ranges) {
  return bindings::MakeGarbageCollected<Highlight>(ranges);
}

Highlight::Highlight(const std::vector<AbstractRange*>& ranges) {
  // A range given twice is in the set once, at its first place.
  for (AbstractRange* const range : ranges) {
    if (range_set_.insert(range).second) {
      ranges_.push_back(range);
    }
  }
}

Highlight::~Highlight() = default;

const bindings::WrapperTypeInfo* Highlight::GetWrapperTypeInfo() const {
  return &bindings::V8Highlight::kWrapperTypeInfo;
}

void Highlight::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  ranges_.Trace(visitor);
  iterators_.Trace(visitor);
}

bool Highlight::Has(AbstractRange* range) const {
  return range_set_.contains(range);
}

void Highlight::AddForBinding(AbstractRange* range,
                              bindings::ExceptionState& exception_state) {
  if (range_set_.insert(range).second) {
    ranges_.push_back(range);
  }
}

bool Highlight::DeleteForBinding(AbstractRange* range) {
  if (!range_set_.erase(range)) {
    return false;
  }
  size_t index = 0;
  while (ranges_[index] != range) {
    ++index;
  }
  PruneIterators();
  for (size_t i = 0; i < iterators_.size(); ++i) {
    iterators_[i]->iterator().WillRemoveEntryAt(index);
  }
  ranges_.EraseIf([range](AbstractRange* item) { return item == range; });
  return true;
}

void Highlight::ClearForBinding() {
  PruneIterators();
  for (size_t i = 0; i < iterators_.size(); ++i) {
    iterators_[i]->iterator().WillClear();
  }
  ranges_.clear();
  range_set_.clear();
}

bindings::PairIterationSource* Highlight::CreateIterationSource() {
  IterationSource* const source =
      bindings::MakeGarbageCollected<IterationSource>(*this);
  // Pruned once there are twice as many as were left the last time, so that
  // a page that keeps many iterators makes each in constant time.
  if (iterators_.size() >= prune_iterators_at_) {
    PruneIterators();
    prune_iterators_at_ = std::max<size_t>(16, iterators_.size() * 2);
  }
  iterators_.push_back(source);
  return source;
}

void Highlight::PruneIterators() {
  iterators_.EraseIf([](IterationSource* const iterator) {
    return !iterator || iterator->iterator().IsFinished();
  });
}

}  // namespace mitto
