// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.h
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry_map_entry.h

#include "mitto/dom/highlight_registry.h"

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_highlight_registry.h"
#include "mitto/dom/highlight.h"
#include "mitto/dom/window.h"

namespace mitto {

class HighlightRegistry::Entry final : public cppgc::GarbageCollected<Entry> {
 public:
  Entry(const std::u16string& name,
        Highlight* highlight,
        uint64_t registration_position)
      : name(name),
        highlight(highlight),
        registration_position(registration_position) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(highlight);
    visitor->Trace(previous);
    visitor->Trace(next);
  }

  const std::u16string name;
  cppgc::Member<Highlight> highlight;
  // Its setting's count, which Chrome's painting reads to stack Highlights
  // of one priority.
  uint64_t registration_position;
  cppgc::Member<Entry> previous;
  cppgc::Member<Entry> next;
};

class HighlightRegistry::IterationSource final
    : public bindings::PairIterationSource {
 public:
  IterationSource(HighlightRegistry& registry,
                  LiveCollectionIterator<Entry>* iterator)
      : registry_(&registry), iterator_(iterator) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(registry_);
    visitor->Trace(iterator_);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    Entry* const entry =
        iterator_->AdvanceAndGetNext(registry_->entries_.head());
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
  const cppgc::Member<LiveCollectionIterator<Entry>> iterator_;
};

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
  entries_.Trace(visitor);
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
  entries_.Append(entry);
  entries_by_name_.emplace(key, entry);
}

bool HighlightRegistry::DeleteForBinding(const std::u16string& key) {
  const auto found = entries_by_name_.find(key);
  if (found == entries_by_name_.end()) {
    return false;
  }
  entries_.Remove(found->second);
  entries_by_name_.erase(found);
  return true;
}

void HighlightRegistry::ClearForBinding() {
  entries_.Clear();
  entries_by_name_.clear();
}

bindings::PairIterationSource* HighlightRegistry::CreateIterationSource() {
  return bindings::MakeGarbageCollected<IterationSource>(
      *this, entries_.CreateIterator());
}

}  // namespace mitto
