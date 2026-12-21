// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSKeywordValue: an ident of the CSS Typed OM, whether CSS knows it or not.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_keyword_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_keyword_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_KEYWORD_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_KEYWORD_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/cssom/css_style_value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// https://drafts.css-houdini.org/css-typed-om-1/#keywordvalue-objects
class CSSKeywordValue final : public CSSStyleValue {
 public:
  // The constructor of the interface.
  static CSSKeywordValue* Create(const std::u16string& keyword,
                                 bindings::ExceptionState& exception_state);

  // The keyword or identifier that `value` is, or null for a property's name,
  // which Blink keeps as no text.
  static CSSKeywordValue* FromCssValue(const CssValue& value);

  static const CSSKeywordValue* From(const CSSStyleValue& value);

  explicit CSSKeywordValue(std::u16string keyword);
  ~CSSKeywordValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The keyword of CSS that the value names, or kInvalid.
  CssValueId KeywordId() const;

  scoped_refptr<const CssValue> ToCssValue() const override;

  // The members of the interface.
  const std::u16string& Value() const { return keyword_; }
  void SetValue(const std::u16string& keyword,
                bindings::ExceptionState& exception_state);

 private:
  std::u16string keyword_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_KEYWORD_VALUE_H_
