// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a value is parsed for: the property as its declaration names it, and
// the shorthand that it is a part of.
//
// Known Gap: Blink also counts random() functions here, and the functions that
// percentages stand in, which the parts of a random() value's name depend on.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_local_context.h

#ifndef MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_
#define MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_

#include <optional>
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
  CssParserLocalContext(const CssParserLocalContext&) = delete;
  CssParserLocalContext& operator=(const CssParserLocalContext&) = delete;
  ~CssParserLocalContext();

  void SetCurrentShorthand(CssPropertyId current_shorthand) {
    current_shorthand_ = current_shorthand;
  }
  void SetUnresolvedProperty(CssPropertyName property_name) {
    unresolved_property_name_ = std::move(property_name);
  }

  // Whether the property is named by an alias.
  bool UseAliasParsing() const {
    return unresolved_property_name_ &&
           !unresolved_property_name_->IsCustomProperty() &&
           IsCssPropertyAlias(unresolved_property_name_->id());
  }

  CssPropertyId CurrentShorthand() const { return current_shorthand_; }
  const std::optional<CssPropertyName>& UnresolvedPropertyName() const {
    return unresolved_property_name_;
  }

 private:
  CssParserLocalContext();

  CssPropertyId current_shorthand_ = CssPropertyId::kInvalid;
  std::optional<CssPropertyName> unresolved_property_name_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_LOCAL_CONTEXT_H_
