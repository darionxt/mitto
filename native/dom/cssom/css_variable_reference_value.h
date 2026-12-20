// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSVariableReferenceValue: a var() in a CSSUnparsedValue.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_style_variable_reference_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_style_variable_reference_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_VARIABLE_REFERENCE_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_VARIABLE_REFERENCE_VALUE_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSUnparsedValue;

// https://drafts.css-houdini.org/css-typed-om-1/#cssvariablereferencevalue
class CSSVariableReferenceValue final : public bindings::ScriptWrappable {
 public:
  // The constructor of the interface.
  static CSSVariableReferenceValue* Create(
      const std::u16string& variable,
      CSSUnparsedValue* fallback,
      bindings::ExceptionState& exception_state);

  CSSVariableReferenceValue(std::u16string variable,
                            CSSUnparsedValue* fallback);
  ~CSSVariableReferenceValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& Variable() const { return variable_; }
  void SetVariable(const std::u16string& variable,
                   bindings::ExceptionState& exception_state);
  CSSUnparsedValue* Fallback() const { return fallback_.Get(); }

 private:
  std::u16string variable_;
  const cppgc::Member<CSSUnparsedValue> fallback_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_VARIABLE_REFERENCE_VALUE_H_
