// What changes in an element's style once every property has its value: display
// by what is around the element and where it is positioned, and what Chrome
// holds some elements to whatever the rules say.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_adjuster.h

#ifndef MITTO_DOM_STYLE_ADJUSTER_H_
#define MITTO_DOM_STYLE_ADJUSTER_H_

namespace mitto {

class Element;
class StyleResolverState;

// StyleAdjuster::AdjustComputedStyle(). `element` is the one whose style it is.
// The parents' styles of the state must be current.
void AdjustComputedStyle(const Element& element, StyleResolverState& state);

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_ADJUSTER_H_
