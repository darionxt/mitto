// What the style generator writes: how each property sets its field of a style.

#ifndef MITTO_STYLE_STYLE_BUILDER_TABLE_H_
#define MITTO_STYLE_STYLE_BUILDER_TABLE_H_

#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"

namespace mitto {

class StyleResolverState;

// Each takes a longhand that is no surrogate and no custom property, and
// ApplyValue() a value that is no CSS-wide keyword and has no reference left.
void ApplyInitial(CssPropertyId property_id, StyleResolverState& state);
void ApplyInherit(CssPropertyId property_id, StyleResolverState& state);
void ApplyValue(CssPropertyId property_id,
                StyleResolverState& state,
                const CssValue& value);

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_BUILDER_TABLE_H_
