// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A longhand's value where its shorthand's holds references, so that nothing
// tells the longhands' values apart before its style is computed:
// https://drafts.csswg.org/css-variables/#variables-in-shorthands
//
// Upstream: third_party/blink/renderer/core/css/css_pending_substitution_value.h
// Upstream: third_party/blink/renderer/core/css/css_pending_substitution_value.cc

#ifndef MITTO_CSS_CSS_PENDING_SUBSTITUTION_VALUE_H_
#define MITTO_CSS_CSS_PENDING_SUBSTITUTION_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssPendingSubstitutionValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kPendingSubstitution;
  }

  CssPendingSubstitutionValue(
      CssPropertyId shorthand_property_id,
      scoped_refptr<const CssUnparsedDeclarationValue> shorthand_value);

  CssPropertyId ShorthandPropertyId() const { return shorthand_property_id_; }
  const CssUnparsedDeclarationValue& ShorthandValue() const {
    return *shorthand_value_;
  }

  // Empty: CSSOM has the longhand without a value.
  std::u16string CssText() const override;

 private:
  ~CssPendingSubstitutionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssPropertyId shorthand_property_id_;
  const scoped_refptr<const CssUnparsedDeclarationValue> shorthand_value_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PENDING_SUBSTITUTION_VALUE_H_
