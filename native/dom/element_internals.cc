// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/element_internals.cc

#include "mitto/dom/element_internals.h"

#include <vector>

#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_element_internals.h"
#include "mitto/dom/custom_state_set.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/shadow_root.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

ExplicitlySetAttrElements::ExplicitlySetAttrElements(
    std::u16string_view name,
    const std::vector<Element*>& elements)
    : name(name) {
  for (Element* element : elements) {
    this->elements.push_back(element);
  }
}

ExplicitlySetAttrElements::~ExplicitlySetAttrElements() = default;

void ExplicitlySetAttrElements::Trace(cppgc::Visitor* visitor) const {
  elements.Trace(visitor);
  visitor->Trace(array);
}

ElementInternals::ElementInternals(HTMLElement& target) : target_(&target) {}

ElementInternals::~ElementInternals() = default;

const bindings::WrapperTypeInfo* ElementInternals::GetWrapperTypeInfo() const {
  return &bindings::V8ElementInternals::kWrapperTypeInfo;
}

void ElementInternals::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(states_);
  explicitly_set_attr_elements_.Trace(visitor);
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

ExplicitlySetAttrElements* ElementInternals::FindExplicitlySetAttrElements(
    std::u16string_view name) const {
  for (size_t i = 0; i < explicitly_set_attr_elements_.size(); ++i) {
    if (explicitly_set_attr_elements_[i]->name == name) {
      return explicitly_set_attr_elements_[i];
    }
  }
  return nullptr;
}

void ElementInternals::ForgetExplicitlySetAttrElements(
    std::u16string_view name) {
  explicitly_set_attr_elements_.EraseIf(
      [name](ExplicitlySetAttrElements* entry) { return entry->name == name; });
}

// Blink's setters also write the attribute into the internals' map of ARIA
// semantics, null for an element of none and "" otherwise, for the
// accessibility tree, which a Page has not; no reflected string reads them.
Element* ElementInternals::GetElementAttribute(std::u16string_view name) const {
  const ExplicitlySetAttrElements* entry = FindExplicitlySetAttrElements(name);
  return entry ? entry->elements[0] : nullptr;
}

void ElementInternals::SetElementAttribute(std::u16string_view name,
                                           Element* element) {
  ForgetExplicitlySetAttrElements(name);
  if (element) {
    explicitly_set_attr_elements_.push_back(
        bindings::MakeGarbageCollected<ExplicitlySetAttrElements>(
            name, std::vector<Element*>{element}));
  }
}

v8::Local<v8::Value> ElementInternals::GetElementArrayAttribute(
    std::u16string_view name) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExplicitlySetAttrElements* const entry = FindExplicitlySetAttrElements(name);
  if (!entry) {
    return v8::Null(isolate);
  }
  if (entry->array.IsEmpty()) {
    // Of the receiver's realm, as Blink's bindings convert the frozen array
    // with its ScriptState, even through another window's getter.
    const v8::Context::Scope realm_scope(
        bindings::ReceiverRealmScope::CreationContext(isolate));
    std::vector<v8::Local<v8::Value>> wrappers;
    for (size_t i = 0; i < entry->elements.size(); ++i) {
      wrappers.push_back(entry->elements[i]->ToV8(isolate));
    }
    entry->array.Reset(isolate, FrozenArray(isolate, wrappers));
  }
  return entry->array.Get(isolate);
}

void ElementInternals::SetElementArrayAttribute(
    std::u16string_view name,
    const std::optional<std::vector<Element*>>& elements) {
  ForgetExplicitlySetAttrElements(name);
  if (elements) {
    explicitly_set_attr_elements_.push_back(
        bindings::MakeGarbageCollected<ExplicitlySetAttrElements>(name,
                                                                  *elements));
  }
}

CustomStateSet* ElementInternals::States() {
  if (!states_) {
    states_ = bindings::MakeGarbageCollected<CustomStateSet>(*target_);
  }
  return states_.Get();
}

}  // namespace mitto
