// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_variable_reference_value.h"

#include <utility>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_variable_reference_value.h"
#include "mitto/dom/cssom/css_unparsed_value.h"

namespace mitto {

namespace {

bool CheckVariable(const std::u16string& variable,
                   bindings::ExceptionState& exception_state) {
  if (!variable.starts_with(u"--")) {
    exception_state.ThrowTypeError("Invalid custom property name");
    return false;
  }
  return true;
}

}  // namespace

// static
CSSVariableReferenceValue* CSSVariableReferenceValue::Create(
    const std::u16string& variable,
    CSSUnparsedValue* fallback,
    bindings::ExceptionState& exception_state) {
  return CheckVariable(variable, exception_state)
             ? bindings::MakeGarbageCollected<CSSVariableReferenceValue>(
                   variable, fallback)
             : nullptr;
}

CSSVariableReferenceValue::CSSVariableReferenceValue(std::u16string variable,
                                                     CSSUnparsedValue* fallback)
    : variable_(std::move(variable)), fallback_(fallback) {}

CSSVariableReferenceValue::~CSSVariableReferenceValue() = default;

const bindings::WrapperTypeInfo* CSSVariableReferenceValue::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSVariableReferenceValue::kWrapperTypeInfo;
}

void CSSVariableReferenceValue::Trace(cppgc::Visitor* visitor) const {
  ScriptWrappable::Trace(visitor);
  visitor->Trace(fallback_);
}

void CSSVariableReferenceValue::SetVariable(
    const std::u16string& variable,
    bindings::ExceptionState& exception_state) {
  if (CheckVariable(variable, exception_state)) {
    variable_ = variable;
  }
}

}  // namespace mitto
