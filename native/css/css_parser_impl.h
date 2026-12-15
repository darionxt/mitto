// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parser of what style sheets and style attributes are made of, as Blink's
// CSSParserImpl: the declarations of a block. css_parser.h has the functions
// that others call.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.cc

#ifndef MITTO_CSS_CSS_PARSER_IMPL_H_
#define MITTO_CSS_CSS_PARSER_IMPL_H_

#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

class CssParserImpl {
 public:
  explicit CssParserImpl(scoped_refptr<const CssParserContext> context);
  CssParserImpl(const CssParserImpl&) = delete;
  CssParserImpl& operator=(const CssParserImpl&) = delete;
  ~CssParserImpl();

  const CssParserContext& context() const { return *context_; }

  // Consumes the declarations of a block, up to the stream's end:
  // https://drafts.csswg.org/css-syntax/#consume-block-contents
  // Rules in it are dropped, as where nothing nests.
  void ConsumeBlockContents(CssTokenStream& stream,
                            CssDeclarationHolder holder);
  // Consumes the value of `unresolved_property`, which is no custom property.
  void ConsumeDeclarationValue(CssTokenStream& stream,
                               CssPropertyId unresolved_property,
                               bool is_in_declaration_list,
                               CssDeclarationHolder holder);
  // Consumes the value of the custom property `variable_name`, and returns
  // whether it is one.
  bool ConsumeVariableValue(CssTokenStream& stream,
                            std::u16string_view variable_name,
                            bool allow_important_annotation,
                            bool is_animation_tainted);
  // Consumes a declaration whose name is next, and returns whether Chrome has
  // the property and it takes the value. Keeps nothing of it.
  bool ConsumeSupportsDeclaration(CssTokenStream& stream);

  // What the functions above parsed, in order.
  std::vector<CssPropertyValue>& ParsedProperties() {
    return parsed_properties_;
  }
  // What they parsed, with the important declarations last and only the last of
  // each property's.
  std::vector<CssPropertyValue> TakeFilteredProperties();
  // The same as a set, in the context's mode.
  scoped_refptr<const CssPropertyValueSet> TakePropertyValueSet();

 private:
  // Consumes a declaration and returns whether it set anything. It leaves the
  // stream
  //
  // - at the token where a colon should be, if there is none;
  // - after the colon, if no property has the name;
  // - and else at its end, whether or not the value was valid.
  //
  // A caller that goes back to parse a nested rule does not need more.
  bool ConsumeDeclaration(CssTokenStream& stream, CssDeclarationHolder holder);

  const scoped_refptr<const CssParserContext> context_;
  std::vector<CssPropertyValue> parsed_properties_;
};

// What holds the declarations of a set with this mode.
CssDeclarationHolder CssDeclarationHolderForMode(CssParserMode mode);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_IMPL_H_
