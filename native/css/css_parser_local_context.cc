// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_local_context.cc

#include "mitto/css/css_parser_local_context.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"

namespace mitto {

CssParserLocalContext::CssParserLocalContext() = default;

CssParserLocalContext::CssParserLocalContext(CssPropertyName property_name,
                                             CssPropertyId current_shorthand)
    : current_shorthand_(current_shorthand),
      unresolved_property_name_(std::move(property_name)) {}

CssParserLocalContext::CssParserLocalContext(
    CssPropertyName property_name,
    CssPropertyId current_shorthand,
    std::u16string custom_function_name,
    int invocation)
    : current_shorthand_(current_shorthand),
      unresolved_property_name_(std::move(property_name)),
      custom_function_name_(std::move(custom_function_name)),
      custom_function_invocation_(invocation) {}

CssParserLocalContext::~CssParserLocalContext() = default;

// static
CssParserLocalContext CssParserLocalContext::WithoutProperty() {
  return CssParserLocalContext();
}

bool CssParserLocalContext::PercentagesDependOnUsedValue() const {
  if (is_in_condition_ || !unresolved_property_name_ ||
      unresolved_property_name_->id() == CssPropertyId::kInvalid ||
      unresolved_property_name_->IsCustomProperty()) {
    return false;
  }
  return CssProperty::Get(ResolveCssPropertyId(unresolved_property_name_->id()))
      .Has(CssProperty::kPercentagesDependOnUsedValue);
}

std::u16string CssParserLocalContext::PropertyName() const {
  if (!unresolved_property_name_ ||
      unresolved_property_name_->id() == CssPropertyId::kInvalid) {
    return std::u16string();
  }
  if (current_shorthand_ != CssPropertyId::kInvalid) {
    return CssPropertyName(current_shorthand_).ToString();
  }
  if (unresolved_property_name_->IsCustomProperty()) {
    return unresolved_property_name_->ToString();
  }
  return CssPropertyName(ResolveCssPropertyId(unresolved_property_name_->id()))
      .ToString();
}

std::u16string CssParserLocalContext::CustomFunctionName() const {
  return custom_function_name_.empty() ? std::u16string()
                                       : custom_function_name_ + u';';
}

std::u16string CssParserLocalContext::CustomFunctionNameAndInvocation() const {
  return custom_function_name_.empty()
             ? std::u16string()
             : base::StrCat(
                   {custom_function_name_,
                    base::NumberToString16(custom_function_invocation_), u";"});
}

}  // namespace mitto
