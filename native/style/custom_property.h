// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A custom property as the cascade sets it: by its tokens alone, or, where the
// document registers it, by the value that they have in its syntax.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.h
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.cc

#ifndef MITTO_STYLE_CUSTOM_PROPERTY_H_
#define MITTO_STYLE_CUSTOM_PROPERTY_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"

namespace mitto {

class ComputedStyleGetters;
class CssValue;
class CssVariableData;
class PropertyRegistration;
class StyleResolverState;

class CustomProperty {
  STACK_ALLOCATED();

 public:
  // `name` outlives it. `registration` is null for a property that is not
  // registered.
  CustomProperty(std::u16string_view name,
                 const PropertyRegistration* registration)
      : name_(name), registration_(registration) {}

  bool IsInherited() const;

  void ApplyInitial(StyleResolverState& state) const;
  void ApplyInherit(StyleResolverState& state) const;
  // `value` is no CSS-wide keyword. It is a declaration's, or one made from
  // others, which only a registered property takes. That has the mark that it
  // came from attr() if `value` does or `is_attr_tainted` says so.
  void ApplyValue(StyleResolverState& state,
                  const CssValue& value,
                  bool is_attr_tainted) const;

 private:
  // Whether the property can have no value at all, as every one but those with
  // a syntax of their own can.
  bool SupportsGuaranteedInvalid() const;
  void ApplyUnset(StyleResolverState& state) const;
  // Sets the property to nothing with null.
  void Set(StyleResolverState& state,
           scoped_refptr<const CssVariableData> data,
           scoped_refptr<const CssValue> value) const;

  const std::u16string_view name_;
  const PropertyRegistration* const registration_;
};

// The computed value of the property in `style`, or null where it has none.
scoped_refptr<const CssValue> CustomPropertyValue(
    const ComputedStyleGetters& style,
    std::u16string_view name);

}  // namespace mitto

#endif  // MITTO_STYLE_CUSTOM_PROPERTY_H_
