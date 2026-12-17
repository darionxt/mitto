// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What attr() takes an attribute's value as:
// https://drafts.csswg.org/css-values-5/#typedef-attr-type
//
// Upstream: third_party/blink/renderer/core/css/css_attr_type.h
// Upstream: third_party/blink/renderer/core/css/css_attr_type.cc

#ifndef MITTO_CSS_CSS_ATTR_TYPE_H_
#define MITTO_CSS_CSS_ATTR_TYPE_H_

#include <optional>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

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

  // The value that the attribute's text is as this type, or null. A reference
  // in `text` counts for none.
  scoped_refptr<const CssValue> Parse(
      std::u16string_view text,
      const CssParserContext& context,
      CssParserLocalContext& local_context) const;

 private:
  std::optional<CssSyntaxDefinition> syntax_;
  std::optional<CssUnit> dimension_unit_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_ATTR_TYPE_H_
