// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A declaration's value as its text alone: a custom property's, or one that
// holds references to substitute when its style is computed.
//
// Upstream: third_party/blink/renderer/core/css/css_unparsed_declaration_value.h
// Upstream: third_party/blink/renderer/core/css/css_unparsed_declaration_value.cc

#ifndef MITTO_CSS_CSS_UNPARSED_DECLARATION_VALUE_H_
#define MITTO_CSS_CSS_UNPARSED_DECLARATION_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssVariableData;

class CssUnparsedDeclarationValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kUnparsedDeclaration;
  }

  // `context` is what the text is parsed in once its references are gone, or
  // null.
  CssUnparsedDeclarationValue(scoped_refptr<const CssVariableData> data,
                              scoped_refptr<const CssParserContext> context);

  const CssVariableData& VariableData() const { return *data_; }
  const CssParserContext* ParserContext() const { return context_.get(); }

  std::u16string CssText() const override;
  bool IsComputationallyIndependent() const override;

 private:
  ~CssUnparsedDeclarationValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssVariableData> data_;
  const scoped_refptr<const CssParserContext> context_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_UNPARSED_DECLARATION_VALUE_H_
