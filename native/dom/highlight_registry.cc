// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.h
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry_map_entry.h

#include "mitto/dom/highlight_registry.h"

#include <algorithm>

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_highlight_registry.h"
#include "mitto/dom/highlight.h"
#include "mitto/dom/live_collection_iterator.h"
#include "mitto/dom/window.h"

namespace mitto {

class HighlightRegistry::IterationSource final
    : public bindings::PairIterationSource {
 public:
  explicit IterationSource(HighlightRegistry& registry)
      : registry_(&registry) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(registry_);
  }

  LiveCollectionIterator& iterator() { return iterator_; }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    Entry* const entry = iterator_.AdvanceAndGetNext(registry_->highlights_);
    if (!entry) {
      return false;
    }
    if (kind != bindings::PairIterationKind::kValue) {
      *key = bindings::ToV8String(isolate, entry->name);
    }
    if (kind != bindings::PairIterationKind::kKey) {
      *value = bindings::ToV8(isolate, entry->highlight.Get());
    }
    return true;
  }

 private:
  const cppgc::Member<HighlightRegistry> registry_;
  LiveCollectionIterator iterator_;
};

HighlightRegistry::Entry::Entry(const std::u16string& name,
                                Highlight* highlight,
                                uint64_t registration_position)
    : name(name),
      highlight(highlight),
      registration_position(registration_position) {}

HighlightRegistry::Entry::~Entry() = default;

void HighlightRegistry::Entry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(highlight);
}

// static
HighlightRegistry* HighlightRegistry::From(Window& window) {
  return window.Highlights();
}

HighlightRegistry::HighlightRegistry() = default;

HighlightRegistry::~HighlightRegistry() = default;

const bindings::WrapperTypeInfo* HighlightRegistry::GetWrapperTypeInfo() const {
  return &bindings::V8HighlightRegistry::kWrapperTypeInfo;
}

void HighlightRegistry::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  highlights_.Trace(visitor);
  iterators_.Trace(visitor);
}

HighlightRegistry::Entry* HighlightRegistry::Find(
    const std::u16string& name) const {
  const auto found = entries_by_name_.find(name);
  return found == entries_by_name_.end() ? nullptr : found->second;
}

bool HighlightRegistry::GetMapEntry(const std::u16string& key,
                                    Highlight*& value) const {
  Entry* const entry = Find(key);
  if (!entry) {
    return false;
  }
  value = entry->highlight.Get();
  return true;
}

bool HighlightRegistry::Has(const std::u16string& key) const {
  return Find(key) != nullptr;
}

void HighlightRegistry::SetForBinding(
    const std::u16string& key,
    Highlight* value,
    bindings::ExceptionState& exception_state) {
  // A name set again keeps its place, as a Map's key does, and takes a new
  // count, so that its Highlight stacks above those set before.
  if (Entry* const entry = Find(key)) {
    entry->highlight = value;
    entry->registration_position = highlights_registered_++;
    return;
  }
  Entry* const entry = bindings::MakeGarbageCollected<Entry>(
      key, value, highlights_registered_++);
  highlights_.push_back(entry);
  entries_by_name_.emplace(key, entry);
}

bool HighlightRegistry::DeleteForBinding(const std::u16string& key) {
  Entry* const entry = Find(key);
  if (!entry) {
    return false;
  }
  size_t index = 0;
  while (highlights_[index] != entry) {
    ++index;
  }
  PruneIterators();
  for (size_t i = 0; i < iterators_.size(); ++i) {
    iterators_[i]->iterator().WillRemoveEntryAt(index);
  }
  highlights_.EraseIf([entry](Entry* item) { return item == entry; });
  entries_by_name_.erase(key);
  return true;
}

void HighlightRegistry::ClearForBinding() {
  PruneIterators();
  for (size_t i = 0; i < iterators_.size(); ++i) {
    iterators_[i]->iterator().WillClear();
  }
  highlights_.clear();
  entries_by_name_.clear();
}

bindings::PairIterationSource* HighlightRegistry::CreateIterationSource() {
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

void HighlightRegistry::PruneIterators() {
  iterators_.EraseIf([](IterationSource* const iterator) {
    return !iterator || iterator->iterator().IsFinished();
  });
}

}  // namespace mitto
