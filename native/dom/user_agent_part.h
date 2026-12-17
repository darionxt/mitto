// The elements of the user agent's shadow trees that a pseudo-element names,
// such as the one in an input that ::placeholder names.
//
// Blink's controls make these trees themselves. A Page makes none, as no script
// sees them, so that an element in no tree stands for such a part where its
// style is asked for.
//
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.cc
// Upstream: third_party/blink/renderer/core/html/html_details_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/file_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_option_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc

#ifndef MITTO_DOM_USER_AGENT_PART_H_
#define MITTO_DOM_USER_AGENT_PART_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class CssPropertyValueSet;
class Document;
class Element;
class Node;

// One part of the shadow tree of `host`.
struct UserAgentPart {
  STACK_ALLOCATED();

 public:
  const Element& host;
  PseudoId id;
};

// Whether the shadow tree of `host` has that part. <geolocation> and its kin
// have a ::permission-icon, which no element stands for yet.
bool HasUserAgentPart(const Element& host, PseudoId id);

// Element::ShadowPseudoId(): what a rule's selector finds the part by.
std::u16string_view ShadowPseudoIdOf(PseudoId id);

// The style attribute of the part, or null for none.
scoped_refptr<const CssPropertyValueSet> InlineStyleOf(
    const UserAgentPart& part);

// An element that is as the part is in any host.
Element* CreateUserAgentPart(Document& document, PseudoId id);

// Whether `host` has a shadow tree of the user agent's without a slot for
// `child`, so that no flat tree has the child.
bool IsHiddenByUserAgent(const Element& host, const Node& child);

// The part of `host` that has the slot for `child`, or kPseudoIdNone where the
// slot is in no part, or where there is none.
PseudoId UserAgentPartAround(const Element& host, const Element& child);

}  // namespace mitto

#endif  // MITTO_DOM_USER_AGENT_PART_H_
