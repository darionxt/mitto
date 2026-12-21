// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/property_registration.cc

#include "mitto/css/property_registration.h"

#include <utility>

#include "base/check.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

// static
scoped_refptr<const PropertyRegistration>
PropertyRegistration::ForDeclaredProperty(
    scoped_refptr<const StyleRuleProperty> rule,
    const CssParserContext& context) {
  // ConvertInitial(). The parser has held the rule to all of it, but in its
  // sheet's context.
  scoped_refptr<const CssValue> initial;
  if (const CssValue* const declared = rule->Descriptors().GetPropertyCssValue(
          CssPropertyName(CssPropertyId::kInitialValue))) {
    CssParserLocalContext local_context(CssPropertyName(rule->Name()),
                                        CssPropertyId::kInvalid);
    initial = rule->Syntax().Parse(To<CssUnparsedDeclarationValue>(*declared)
                                       .VariableData()
                                       .OriginalText(),
                                   context, local_context);
    if (!initial || !initial->IsComputationallyIndependent()) {
      return nullptr;
    }
  } else if (!rule->Syntax().IsUniversal()) {
    return nullptr;
  }
  const CssSyntaxDefinition& syntax = rule->Syntax();
  const bool inherits = rule->Inherits();
  return base::MakeRefCounted<PropertyRegistration>(
      syntax, inherits, std::move(initial), std::move(rule));
}

PropertyRegistration::PropertyRegistration(
    CssSyntaxDefinition syntax,
    bool inherits,
    scoped_refptr<const CssValue> initial,
    scoped_refptr<const StyleRuleProperty> rule)
    : syntax_(std::move(syntax)),
      inherits_(inherits),
      initial_(std::move(initial)),
      rule_(std::move(rule)) {
  DCHECK(initial_ || syntax_.IsUniversal());
}

PropertyRegistration::~PropertyRegistration() = default;

}  // namespace mitto
