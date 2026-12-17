// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a value is parsed for: the property as its declaration names it, and
// the shorthand that it is a part of, with what names its random() values.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_local_context.h

#ifndef MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_
#define MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_

#include <optional>
#include <string>
#include <utility>

#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

class CssParserLocalContext {
  STACK_ALLOCATED();

 public:
  // For a value of no property, such as a descriptor's or a media query's.
  static CssParserLocalContext WithoutProperty();

  // `property_name` may be an alias, which some parse in a way of their own.
  CssParserLocalContext(CssPropertyName property_name,
                        CssPropertyId current_shorthand);
  // For a value in the body of the function `custom_function_name` of an
  // @function, which the cascade works out for its `invocation`th call.
  CssParserLocalContext(CssPropertyName property_name,
                        CssPropertyId current_shorthand,
                        std::u16string custom_function_name,
                        int invocation);
  CssParserLocalContext(const CssParserLocalContext&) = delete;
  CssParserLocalContext& operator=(const CssParserLocalContext&) = delete;
  ~CssParserLocalContext();

  void SetCurrentShorthand(CssPropertyId current_shorthand) {
    current_shorthand_ = current_shorthand;
  }
  void SetUnresolvedProperty(CssPropertyName property_name) {
    unresolved_property_name_ = std::move(property_name);
  }
  // For a value in a condition of if(), whose percentages are of no size.
  void SetIsInCondition() { is_in_condition_ = true; }

  // Whether the property is named by an alias.
  bool UseAliasParsing() const {
    return unresolved_property_name_ &&
           !unresolved_property_name_->IsCustomProperty() &&
           IsCssPropertyAlias(unresolved_property_name_->id());
  }

  // The name that goes into the key of a random() value: the shorthand's that
  // the value stands in, or the property's own one. Empty without a property.
  std::u16string PropertyName() const;
  // What comes before it there for a value in a function, such as "--f;", and
  // for one whose key is an element's, "--f1;". Empty outside a function.
  std::u16string CustomFunctionName() const;
  std::u16string CustomFunctionNameAndInvocation() const;

  // Whether a percentage is of a size that only layout knows, as a width's is.
  bool PercentagesDependOnUsedValue() const;

  // How many random() values the property's value has had, and the place of the
  // one being parsed, from 1.
  void IncrementRandomValueCount() { ++random_value_count_; }
  void SetRandomValueCount(int count) { random_value_count_ = count; }
  int RandomValueCount() const { return random_value_count_; }
  int CurrentRandomValueIndex() const { return random_value_count_ + 1; }

  CssPropertyId CurrentShorthand() const { return current_shorthand_; }
  const std::optional<CssPropertyName>& UnresolvedPropertyName() const {
    return unresolved_property_name_;
  }

 private:
  CssParserLocalContext();

  CssPropertyId current_shorthand_ = CssPropertyId::kInvalid;
  std::optional<CssPropertyName> unresolved_property_name_;
  std::u16string custom_function_name_;
  int custom_function_invocation_ = 0;
  int random_value_count_ = 0;
  bool is_in_condition_ = false;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_
