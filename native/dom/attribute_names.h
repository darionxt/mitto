// The names of attributes that Blink has a name for, so that nothing in the
// Runtime but a selector, attr() or a script reads any other.
//
// Upstream: third_party/blink/renderer/core/html/html_attribute_names.json5
// Upstream: third_party/blink/renderer/core/mathml/mathml_attribute_names.json5
// Upstream: third_party/blink/renderer/core/svg/svg_attribute_names.json5

#ifndef MITTO_DOM_ATTRIBUTE_NAMES_H_
#define MITTO_DOM_ATTRIBUTE_NAMES_H_

#include <string_view>

namespace mitto {

// Whether HTML, SVG or MathML has an attribute of the name in no namespace, or
// may have one: all that start as an event handler's do count.
bool IsKnownAttribute(std::u16string_view local_name);

}  // namespace mitto

#endif  // MITTO_DOM_ATTRIBUTE_NAMES_H_
