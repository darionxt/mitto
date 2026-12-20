// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a custom property is registered with, by CSS.registerProperty() or an
// @property rule: its syntax, whether it inherits, and its initial value. It
// never changes. The types that Blink's keeps for the interpolation of the
// property come with Web Animations.
//
// Upstream: third_party/blink/renderer/core/css/property_registration.h
// Upstream: third_party/blink/renderer/core/css/property_registration.cc

#ifndef MITTO_CSS_PROPERTY_REGISTRATION_H_
#define MITTO_CSS_PROPERTY_REGISTRATION_H_

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_value.h"
#include "mitto/css/style_rule.h"

namespace mitto {

class PropertyRegistration final
    : public base::RefCounted<PropertyRegistration> {
 public:
  // Blink's MaybeCreateForDeclaredProperty(): the registration that `rule` asks
  // for, whose initial value parses in `context`, the document's, and not in
  // the sheet's, or null if it does not parse there.
  static scoped_refptr<const PropertyRegistration> ForDeclaredProperty(
      scoped_refptr<const StyleRuleProperty> rule,
      const CssParserContext& context);

  // `initial` is null only for a universal syntax. `rule` is the one that
  // declares the property, null for CSS.registerProperty().
  PropertyRegistration(CssSyntaxDefinition syntax,
                       bool inherits,
                       scoped_refptr<const CssValue> initial,
                       scoped_refptr<const StyleRuleProperty> rule = nullptr);
  PropertyRegistration(const PropertyRegistration&) = delete;
  PropertyRegistration& operator=(const PropertyRegistration&) = delete;

  const CssSyntaxDefinition& Syntax() const { return syntax_; }
  bool Inherits() const { return inherits_; }
  const CssValue* Initial() const { return initial_.get(); }
  const StyleRuleProperty* PropertyRule() const { return rule_.get(); }

 private:
  friend class base::RefCounted<PropertyRegistration>;
  ~PropertyRegistration();

  const CssSyntaxDefinition syntax_;
  const bool inherits_;
  const scoped_refptr<const CssValue> initial_;
  const scoped_refptr<const StyleRuleProperty> rule_;
};

}  // namespace mitto

#endif  // MITTO_CSS_PROPERTY_REGISTRATION_H_
