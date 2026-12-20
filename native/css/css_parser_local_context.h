// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a value is parsed for: the property as its declaration names it, the
// shorthand that it is a part of, with what names its random() values, and the
// functions that the value being parsed is in.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_local_context.h

#ifndef MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_
#define MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"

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

  // The function a value is being parsed in, for as long as it lives: a
  // percentage in `color-mix()` is a share of a color, while one in
  // `translate()` is of a box that only layout knows.
  class FunctionLocalContext {
    STACK_ALLOCATED();

   public:
    FunctionLocalContext(CssValueId function_id,
                         CssParserLocalContext& local_context)
        : local_context_(local_context) {
      local_context_.functions_stack_.push_back(function_id);
    }
    FunctionLocalContext(const FunctionLocalContext&) = delete;
    FunctionLocalContext& operator=(const FunctionLocalContext&) = delete;
    ~FunctionLocalContext() {
      DCHECK(!local_context_.functions_stack_.empty());
      local_context_.functions_stack_.pop_back();
    }

   private:
    CssParserLocalContext& local_context_;
  };

  // Whether a percentage is of a size that only layout knows, as a width's is:
  // the innermost function's answer, else the property's. A random() value
  // with such percentages stays a random(fixed ...) one when computed.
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

  bool InFunctionContext() const { return !functions_stack_.empty(); }

  CssPropertyId current_shorthand_ = CssPropertyId::kInvalid;
  std::optional<CssPropertyName> unresolved_property_name_;
  std::u16string custom_function_name_;
  int custom_function_invocation_ = 0;
  int random_value_count_ = 0;
  bool is_in_condition_ = false;
  std::vector<CssValueId> functions_stack_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_
