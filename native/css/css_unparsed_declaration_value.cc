// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_unparsed_declaration_value.h"

#include <utility>

#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

CssUnparsedDeclarationValue::CssUnparsedDeclarationValue(
    scoped_refptr<const CssVariableData> data,
    scoped_refptr<const CssParserContext> context)
    : CssValue(Type::kUnparsedDeclaration),
      data_(std::move(data)),
      context_(std::move(context)) {
  DCHECK(data_);
}

CssUnparsedDeclarationValue::~CssUnparsedDeclarationValue() = default;

std::u16string CssUnparsedDeclarationValue::CssText() const {
  return data_->Serialize();
}

bool CssUnparsedDeclarationValue::IsComputationallyIndependent() const {
  return !data_->NeedsVariableResolution();
}

bool CssUnparsedDeclarationValue::EqualsSameType(const CssValue& other) const {
  return *data_ == *To<CssUnparsedDeclarationValue>(other).data_;
}

}  // namespace mitto
