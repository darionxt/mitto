// The declarations that the attributes of an element stand for, such as
// `width` and `bgcolor`: presentational hints, which come after the user
// agent's rules and before the author's.
//
// Blink has each class of element say which attributes it maps. Here one table
// has them all by the element's name, as nothing else asks the classes.
//
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc

#ifndef MITTO_DOM_PRESENTATIONAL_HINTS_H_
#define MITTO_DOM_PRESENTATIONAL_HINTS_H_

#include <optional>
#include <string_view>

#include "base/memory/scoped_refptr.h"

namespace mitto {

class Color;
class CssPropertyValueSet;
class Element;

// Element::PresentationAttributeStyle(): what each attribute of `element`
// stands for by itself, or null for nothing.
scoped_refptr<const CssPropertyValueSet> PresentationAttributeStyle(
    const Element& element);

// Element::AdditionalPresentationAttributeStyle(): what a table and its parts
// get from several attributes of the table together, or null.
scoped_refptr<const CssPropertyValueSet> AdditionalPresentationAttributeStyle(
    const Element& element);

// HTMLElement::HasDirectionAuto(): whether the direction of `element` is that
// of its text.
bool HasDirectionAuto(const Element& element);

// HTMLElement::ParseColorWithLegacyRules(): the color that an attribute names,
// which is one for almost any text.
std::optional<Color> ParseColorWithLegacyRules(std::u16string_view value);

}  // namespace mitto

#endif  // MITTO_DOM_PRESENTATIONAL_HINTS_H_
