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

// Where a value has come from that cannot say so itself. The property's data
// has the marks for as long as the property has the value.
struct CustomPropertyMarks {
  // An animation, whose value no property that affects animations takes:
  // https://drafts.csswg.org/css-variables/#animation-tainted
  bool is_animation_tainted = false;
  // attr(), so that no URL is made of the value:
  // https://drafts.csswg.org/css-values-5/#attr-security
  bool is_attr_tainted = false;
};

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
  // others, which only a registered property takes. `marks` are those of a
  // registered property, on top of the mark for attr() that a declaration has.
  void ApplyValue(StyleResolverState& state,
                  const CssValue& value,
                  const CustomPropertyMarks& marks) const;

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
