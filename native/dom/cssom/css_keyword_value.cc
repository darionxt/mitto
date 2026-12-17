// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_keyword_value.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_keyword_value.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_wide_keyword_value.h"

namespace mitto {

namespace {

bool CheckKeyword(const std::u16string& keyword,
                  bindings::ExceptionState& exception_state) {
  if (keyword.empty()) {
    exception_state.ThrowTypeError(
        "CSSKeywordValue does not support empty strings");
    return false;
  }
  return true;
}

}  // namespace

// static
CSSKeywordValue* CSSKeywordValue::Create(
    const std::u16string& keyword,
    bindings::ExceptionState& exception_state) {
  return CheckKeyword(keyword, exception_state)
             ? bindings::MakeGarbageCollected<CSSKeywordValue>(keyword)
             : nullptr;
}

CSSKeywordValue::CSSKeywordValue(std::u16string keyword)
    : CSSStyleValue(Kind::kKeyword), keyword_(std::move(keyword)) {}

CSSKeywordValue::~CSSKeywordValue() = default;

const bindings::WrapperTypeInfo* CSSKeywordValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSKeywordValue::kWrapperTypeInfo;
}

CssValueId CSSKeywordValue::KeywordId() const {
  return CssValueIdFromName(keyword_);
}

scoped_refptr<const CssValue> CSSKeywordValue::ToCssValue() const {
  const CssValueId id = KeywordId();
  switch (id) {
    case CssValueId::kInvalid:
      return base::MakeRefCounted<CssCustomIdentValue>(keyword_);
    // Blink has revert-layer and revert-rule as plain idents here, whose text
    // is the same.
    case CssValueId::kInherit:
    case CssValueId::kInitial:
    case CssValueId::kUnset:
    case CssValueId::kRevert:
      return base::MakeRefCounted<CssWideKeywordValue>(id);
    default:
      return base::MakeRefCounted<CssIdentifierValue>(id);
  }
}

void CSSKeywordValue::SetValue(const std::u16string& keyword,
                               bindings::ExceptionState& exception_state) {
  if (CheckKeyword(keyword, exception_state)) {
    keyword_ = keyword;
  }
}

}  // namespace mitto
