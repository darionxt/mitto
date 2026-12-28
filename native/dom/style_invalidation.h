// What a change of the document does to the styles that its elements have: the
// DOM tells here of each change, and the document's StyleEngine marks the
// elements that the change can reach through the rules, by RuleFeatures.
//
// What elements look like follows from far more than selectors: a form control
// answers for its form, a cell takes attributes of its table, and the direction
// of an element can come from its text. Only the changes that pages make most
// are told apart, which are those of a class, an ID, the style attribute, an
// attribute that nothing but a selector reads, and of children that are no more
// than elements, text, forms and controls. All others renew every style.
//
// Nothing is to be done before a style was asked for, nor for a node in no
// document. Changes of the inline style, of pseudo-classes and of text, and the
// end of an element's children, which no other number counts, run what waits
// for the next change of a style (style_version.h) in any case.

#ifndef MITTO_DOM_STYLE_INVALIDATION_H_
#define MITTO_DOM_STYLE_INVALIDATION_H_

#include <string>

#include "mitto/css/css_selector.h"

namespace mitto {

class CharacterData;
class Document;
class Element;
class HTMLFormElement;
class Node;
struct QualifiedName;

namespace style_invalidation {

// Each comes after the change.

// Anything else of the document.
void DidChangeDocument(Document& document);
// The values are null for no attribute.
void DidChangeAttribute(Element& element,
                        const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value);
void DidChangeInlineStyle(Element& element);
// Element::SetNeedsStyleRecalc() with kLocalStyleChange: what no selector asks
// for, but its Element::AdjustStyle(), say.
void DidChangeStyleOf(Element& element);
// Element::PseudoStateChanged().
void DidChangePseudoClass(Element& element, CssPseudoType type);
// The control's form owner is another; each is null for none.
void DidChangeForm(Element& control,
                   HTMLFormElement* old_form,
                   HTMLFormElement* new_form);
// `child` is in `parent` now.
void DidInsertChild(Node& parent, Node& child);
// `child` was in `parent`, between these two, which are null for none.
void DidRemoveChild(Node& parent,
                    Node& child,
                    const Node* previous,
                    const Node* next);
void DidChangeText(CharacterData& text);
// StyleEngine::FirstBodyElementChanged(): another body element is the
// document's first, or none is.
void DidChangeFirstBodyElement(Document& document);
// Its last child is known from now on.
void DidFinishParsingChildren(Element& element);

}  // namespace style_invalidation

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_INVALIDATION_H_
