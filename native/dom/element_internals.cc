// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/element_internals.cc

#include "mitto/dom/element_internals.h"

#include "mitto/bindings/v8_element_internals.h"
#include "mitto/dom/custom_state_set.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

ElementInternals::ElementInternals(HTMLElement& target) : target_(&target) {}

ElementInternals::~ElementInternals() = default;

const bindings::WrapperTypeInfo* ElementInternals::GetWrapperTypeInfo() const {
  return &bindings::V8ElementInternals::kWrapperTypeInfo;
}

void ElementInternals::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(states_);
}

mitto::ShadowRoot* ElementInternals::ShadowRoot() const {
  mitto::ShadowRoot* const shadow_root = target_->GetShadowRoot();
  return shadow_root && shadow_root->IsAvailableToElementInternals()
             ? shadow_root
             : nullptr;
}

std::optional<std::u16string>
ElementInternals::ReflectedNullableStringAttribute(
    std::u16string_view name) const {
  const auto found = accessibility_semantics_.find(name);
  if (found == accessibility_semantics_.end()) {
    return std::nullopt;
  }
  return found->second;
}

void ElementInternals::SetReflectedNullableStringAttribute(
    std::u16string_view name,
    const std::optional<std::u16string>& value) {
  if (!value) {
    if (const auto found = accessibility_semantics_.find(name);
        found != accessibility_semantics_.end()) {
      accessibility_semantics_.erase(found);
    }
    return;
  }
  accessibility_semantics_.insert_or_assign(std::u16string(name), *value);
}

CustomStateSet* ElementInternals::States() {
  if (!states_) {
    states_ = bindings::MakeGarbageCollected<CustomStateSet>(*target_);
  }
  return states_.Get();
}

}  // namespace mitto
