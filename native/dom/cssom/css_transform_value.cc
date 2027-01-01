// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_transform_value.h"

#include <stddef.h>

#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_transform_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/dom/cssom/css_transform_component.h"
#include "mitto/dom/dom_matrix.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

// static
CSSTransformValue* CSSTransformValue::Create(
    const std::vector<CSSTransformComponent*>& components,
    bindings::ExceptionState& exception_state) {
  if (components.empty()) {
    exception_state.ThrowTypeError(
        "CSSTransformValue must have at least one component");
    return nullptr;
  }
  auto* const value = bindings::MakeGarbageCollected<CSSTransformValue>();
  for (CSSTransformComponent* const component : components) {
    value->components_.push_back(component);
  }
  return value;
}

// static
CSSTransformValue* CSSTransformValue::FromCssValue(const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return nullptr;
  }
  auto* const result = bindings::MakeGarbageCollected<CSSTransformValue>();
  for (const scoped_refptr<const CssValue>& function : *list) {
    CSSTransformComponent* const component =
        CSSTransformComponent::FromCssValue(*function);
    if (!component) {
      return nullptr;
    }
    result->components_.push_back(component);
  }
  return result;
}

CSSTransformValue::CSSTransformValue() : CSSStyleValue(Kind::kTransform) {}

CSSTransformValue::~CSSTransformValue() = default;

const bindings::WrapperTypeInfo* CSSTransformValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSTransformValue::kWrapperTypeInfo;
}

void CSSTransformValue::Trace(cppgc::Visitor* visitor) const {
  CSSStyleValue::Trace(visitor);
  visitor->Trace(components_);
}

scoped_refptr<const CssValue> CSSTransformValue::ToCssValue() const {
  CssValueList::Values values;
  for (size_t i = 0; i < components_.size(); ++i) {
    values.push_back(components_[i]->ToCssValue());
    if (!values.back()) {
      return nullptr;
    }
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

uint32_t CSSTransformValue::Length() const {
  return static_cast<uint32_t>(components_.size());
}

CSSTransformComponent* CSSTransformValue::AnonymousIndexedGetter(
    uint32_t index) const {
  return components_[index];
}

void CSSTransformValue::AnonymousIndexedSetter(
    uint32_t index,
    CSSTransformComponent* component,
    bindings::ExceptionState& exception_state) {
  if (index > components_.size()) {
    ThrowIndexOutsideRange(index, Length(), exception_state);
  } else if (index == components_.size()) {
    components_.push_back(component);
  } else {
    components_.set(index, component);
  }
}

bool CSSTransformValue::Is2D() const {
  for (size_t i = 0; i < components_.size(); ++i) {
    if (!components_[i]->Is2D()) {
      return false;
    }
  }
  return true;
}

DOMMatrix* CSSTransformValue::ToMatrix(
    bindings::ExceptionState& exception_state) const {
  // Of several components without a matrix, a page sees the error of the last,
  // as in Blink, where each throws its own over the one before.
  std::vector<cppgc::Persistent<DOMMatrix>> matrices(components_.size());
  for (size_t i = matrices.size(); i > 0; --i) {
    matrices[i - 1] = components_[i - 1]->ToMatrix(exception_state);
    if (!matrices[i - 1]) {
      return nullptr;
    }
  }
  DOMMatrix* const result = DOMMatrix::Create();
  for (const cppgc::Persistent<DOMMatrix>& matrix : matrices) {
    result->MultiplySelf(*matrix);
  }
  return result;
}

}  // namespace mitto
