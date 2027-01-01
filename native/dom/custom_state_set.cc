// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_state_set.cc

#include "mitto/dom/custom_state_set.h"

#include <algorithm>

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_custom_state_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/element.h"

namespace mitto {

class CustomStateSet::IterationSource final
    : public bindings::PairIterationSource {
 public:
  explicit IterationSource(CustomStateSet& states) : states_(&states) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(states_);
  }

  // Blink's DidEraseAt(): the item at `erased_index` went, so that one this
  // iterator has passed moves the next item back by one.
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
    if (index_ >= states_->list_.size()) {
      return false;
    }
    // A setlike's item is its own key.
    const v8::Local<v8::Value> item =
        bindings::ToV8String(isolate, states_->list_[index_++]);
    *key = item;
    *value = item;
    return true;
  }

 private:
  const cppgc::Member<CustomStateSet> states_;
  size_t index_ = 0;
};

CustomStateSet::CustomStateSet(Element& element) : element_(&element) {}

CustomStateSet::~CustomStateSet() = default;

const bindings::WrapperTypeInfo* CustomStateSet::GetWrapperTypeInfo() const {
  return &bindings::V8CustomStateSet::kWrapperTypeInfo;
}

void CustomStateSet::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(element_);
  visitor->Trace(iterators_);
}

void CustomStateSet::Add(const std::u16string& value,
                         bindings::ExceptionState& exception_state) {
  if (!Has(value)) {
    list_.push_back(value);
    element_->PseudoStateChanged(CssPseudoType::kState);
  }
}

bool CustomStateSet::Has(const std::u16string& value) const {
  return std::find(list_.begin(), list_.end(), value) != list_.end();
}

bool CustomStateSet::DeleteForBinding(const std::u16string& value) {
  const auto found = std::find(list_.begin(), list_.end(), value);
  if (found == list_.end()) {
    return false;
  }
  const size_t index = static_cast<size_t>(found - list_.begin());
  list_.erase(found);
  element_->PseudoStateChanged(CssPseudoType::kState);
  // The live iterators move back, and the ones that the collector took go, as
  // they do from Blink's weak set of them.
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

void CustomStateSet::ClearForBinding() {
  list_.clear();
  element_->PseudoStateChanged(CssPseudoType::kState);
}

bindings::PairIterationSource* CustomStateSet::CreateIterationSource() {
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

}  // namespace mitto
