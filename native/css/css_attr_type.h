// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What attr() takes an attribute's value as:
// https://drafts.csswg.org/css-values-5/#typedef-attr-type
//
// Known Gap: it does not parse an attribute's value, which needs the computed
// style that asks for it.
//
// Upstream: third_party/blink/renderer/core/css/css_attr_type.h
// Upstream: third_party/blink/renderer/core/css/css_attr_type.cc

#ifndef MITTO_CSS_CSS_ATTR_TYPE_H_
#define MITTO_CSS_CSS_ATTR_TYPE_H_

#include <optional>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

class CssAttrType {
 public:
  // The type at the next token, or nullopt. As in Blink, it consumes an ident
  // that is no type, and then holds kUnknown.
  static std::optional<CssAttrType> Consume(
      CssTokenStream& stream,
      const bindings::RuntimeFeatureSet& features);

  // The string that the attribute holds, which is what attr() has without a
  // type.
  CssAttrType();
  CssAttrType(const CssAttrType&);
  CssAttrType& operator=(const CssAttrType&);
  ~CssAttrType();

  bool IsString() const { return !syntax_ && !dimension_unit_; }
  // Set for type(), and for a unit, "%" or "number".
  const std::optional<CssSyntaxDefinition>& syntax() const { return syntax_; }
  const std::optional<CssUnit>& dimension_unit() const {
    return dimension_unit_;
  }

 private:
  std::optional<CssSyntaxDefinition> syntax_;
  std::optional<CssUnit> dimension_unit_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_ATTR_TYPE_H_
