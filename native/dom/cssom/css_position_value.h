// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSPositionValue: a point by two lengths or percentages.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_position_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_position_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_POSITION_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_POSITION_VALUE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSNumericValue;

// https://drafts.css-houdini.org/css-typed-om-1/#positionvalue-objects, which
// the specification has since taken out.
class CSSPositionValue final : public CSSStyleValue {
 public:
  // The constructor of the interface.
  static CSSPositionValue* Create(CSSNumericValue* x,
                                  CSSNumericValue* y,
                                  bindings::ExceptionState& exception_state);

  // Null for what is no position.
  static CSSPositionValue* FromCssValue(const CssValue& value);

  CSSPositionValue(CSSNumericValue* x, CSSNumericValue* y);
  ~CSSPositionValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // CSSStyleValue:
  scoped_refptr<const CssValue> ToCssValue() const override;

  // The members of the interface.
  CSSNumericValue* X() const { return x_.Get(); }
  void SetX(CSSNumericValue* x, bindings::ExceptionState& exception_state);
  CSSNumericValue* Y() const { return y_.Get(); }
  void SetY(CSSNumericValue* y, bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<CSSNumericValue> x_;
  cppgc::Member<CSSNumericValue> y_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_POSITION_VALUE_H_
