// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/view_transition_type_set.h"

#include <algorithm>

#include "base/strings/string_util.h"
#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_view_transition_type_set.h"
#include "mitto/dom/view_transition_run.h"

namespace mitto {

class ViewTransitionTypeSet::IterationSource final
    : public bindings::PairIterationSource {
 public:
  explicit IterationSource(ViewTransitionTypeSet& types) : types_(&types) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(types_);
  }

  // The type at `erased_index` went, so that one this iterator has passed moves
  // the next one back.
  void DidEraseAt(size_t erased_index) {
    if (erased_index < index_) {
      --index_;
    }
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    if (index_ >= types_->types_.size()) {
      return false;
    }
    // A setlike's item is its own key.
    const v8::Local<v8::Value> item =
        bindings::ToV8String(isolate, types_->types_[index_++]);
    *key = item;
    *value = item;
    return true;
  }

 private:
  const cppgc::Member<ViewTransitionTypeSet> types_;
  size_t index_ = 0;
};

// static
bool ViewTransitionTypeSet::IsValidType(std::u16string_view type) {
  const std::u16string lower = base::ToLowerASCII(type);
  return lower != u"none" && !lower.starts_with(u"-ua-");
}

ViewTransitionTypeSet::ViewTransitionTypeSet(
    ViewTransitionRun* run,
    const std::vector<std::u16string>& types)
    : run_(run) {
  for (const std::u16string& type : types) {
    AddInternal(type);
  }
}

ViewTransitionTypeSet::~ViewTransitionTypeSet() = default;

const bindings::WrapperTypeInfo* ViewTransitionTypeSet::GetWrapperTypeInfo()
    const {
  return &bindings::V8ViewTransitionTypeSet::kWrapperTypeInfo;
}

void ViewTransitionTypeSet::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(run_);
  visitor->Trace(iterators_);
}

void ViewTransitionTypeSet::Add(const std::u16string& value,
                                bindings::ExceptionState& exception_state) {
  AddInternal(value);
  DidChange();
}

bool ViewTransitionTypeSet::Has(const std::u16string& value) const {
  return std::ranges::contains(types_, value);
}

bool ViewTransitionTypeSet::DeleteForBinding(const std::u16string& value) {
  const auto found = std::ranges::find(types_, value);
  if (found == types_.end()) {
    return false;
  }
  const size_t index = static_cast<size_t>(found - types_.begin());
  types_.erase(found);
  DidChange();
  // The live iterators move back, and the ones that the collector took go.
  iterators_.EraseIf([index](IterationSource* const iterator) {
    if (!iterator) {
      return true;
    }
    iterator->DidEraseAt(index);
    return false;
  });
  compact_iterators_at_ = std::max<size_t>(16, iterators_.size() * 2);
  return true;
}

void ViewTransitionTypeSet::ClearForBinding() {
  types_.clear();
  DidChange();
}

bindings::PairIterationSource* ViewTransitionTypeSet::CreateIterationSource() {
  IterationSource* const source =
      bindings::MakeGarbageCollected<IterationSource>(*this);
  // The iterators that the collector took leave nulls, which go once the set
  // has made twice as many as were left the last time.
  if (iterators_.size() >= compact_iterators_at_) {
    iterators_.EraseIf([](const IterationSource* other) { return !other; });
    compact_iterators_at_ = std::max<size_t>(16, iterators_.size() * 2);
  }
  iterators_.push_back(source);
  return source;
}

void ViewTransitionTypeSet::AddInternal(const std::u16string& type) {
  if (!Has(type)) {
    types_.push_back(type);
  }
}

void ViewTransitionTypeSet::DidChange() {
  if (run_) {
    run_->DidChangeTypes();
  }
}

}  // namespace mitto
