// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A value that the Typed OM has no class for. A page sees a CSSStyleValue of
// its text, which nothing but the property that it came from takes.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_unsupported_style_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_unsupported_color.h

#ifndef MITTO_DOM_CSSOM_CSS_UNSUPPORTED_STYLE_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_UNSUPPORTED_STYLE_VALUE_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_style_value.h"

namespace mitto {

class CSSUnsupportedStyleValue final : public CSSStyleValue {
 public:
  // No property takes one without a `name`, such as a color that came from a
  // property that the Typed OM has no colors for.
  CSSUnsupportedStyleValue(std::optional<CssPropertyName> name,
                           std::u16string css_text);
  ~CSSUnsupportedStyleValue() override;

  static const CSSUnsupportedStyleValue* From(const CSSStyleValue& value);

  // The same value of another text.
  CSSUnsupportedStyleValue* WithCssText(std::u16string css_text) const;

  bool IsValidFor(const CssPropertyName& name) const { return name_ == name; }

  // CSSStyleValue:
  // Always null: a property parses the text instead.
  scoped_refptr<const CssValue> ToCssValue() const override;
  std::u16string ToString() const override;

 private:
  const std::optional<CssPropertyName> name_;
  const std::u16string css_text_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_UNSUPPORTED_STYLE_VALUE_H_
