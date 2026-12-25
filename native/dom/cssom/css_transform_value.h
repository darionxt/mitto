// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSTransformValue: a list of transform functions.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_transform_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_transform_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_TRANSFORM_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_TRANSFORM_VALUE_H_

#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSTransformComponent;
class DOMMatrix;

// https://drafts.css-houdini.org/css-typed-om-1/#csstransformvalue
class CSSTransformValue final : public CSSStyleValue {
 public:
  // The constructor of the interface.
  static CSSTransformValue* Create(
      const std::vector<CSSTransformComponent*>& components,
      bindings::ExceptionState& exception_state);

  // Null for what is no list of transform functions, or one with a function
  // that CSSTransformComponent::FromCssValue() has no component for.
  static CSSTransformValue* FromCssValue(const CssValue& value);

  CSSTransformValue();
  ~CSSTransformValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // CSSStyleValue:
  scoped_refptr<const CssValue> ToCssValue() const override;

  // The members of the interface.
  uint32_t Length() const;
  CSSTransformComponent* AnonymousIndexedGetter(uint32_t index) const;
  void AnonymousIndexedSetter(uint32_t index,
                              CSSTransformComponent* component,
                              bindings::ExceptionState& exception_state);
  bool Is2D() const;
  DOMMatrix* ToMatrix(bindings::ExceptionState& exception_state) const;

 private:
  HeapVector<CSSTransformComponent> components_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_TRANSFORM_VALUE_H_
