// Sets the fields of a style from the values that its cascade chose.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.cc

#ifndef MITTO_STYLE_STYLE_BUILDER_H_
#define MITTO_STYLE_STYLE_BUILDER_H_

#include "mitto/css/css_value.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

// Applies `value` to a longhand that is no surrogate, or to a custom property.
// Of the CSS-wide keywords, only inherit, initial and unset are left by now,
// and of the values with references only custom properties' that had them
// replaced.
void ApplyProperty(const CssPropertyRef& property,
                   const CssValue& value,
                   StyleResolverState& state);

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_BUILDER_H_
