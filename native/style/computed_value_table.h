// What the style generator writes: the value that each longhand has in a style.

#ifndef MITTO_STYLE_COMPUTED_VALUE_TABLE_H_
#define MITTO_STYLE_COMPUTED_VALUE_TABLE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_value.h"

namespace mitto {

class ComputedStyle;

// Null for a shorthand, for a side of the flow's directions, such as
// margin-inline-start, and for a property whose value the style does not hold.
scoped_refptr<const CssValue> LonghandValue(CssPropertyId property_id,
                                            const ComputedStyle& style,
                                            CssValuePhase phase);

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_VALUE_TABLE_H_
