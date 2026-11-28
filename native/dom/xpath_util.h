// What XPath reads of a node, as Blink's xpath_util.h has it: its string
// value, and which nodes an expression may start from.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_util.h
// Upstream: third_party/blink/renderer/core/xml/xpath_util.cc

#ifndef MITTO_DOM_XPATH_UTIL_H_
#define MITTO_DOM_XPATH_UTIL_H_

#include <string>

namespace mitto {

class Node;

namespace xpath {

// Whether `node` has no parent: a document, or the top of a tree that is in
// none.
bool IsRootDomNode(const Node* node);

// XPath's string value of `node`: the data of a text, comment, processing
// instruction or attribute, the text of every Text node under an element or a
// root, and nothing for any other.
std::u16string StringValue(const Node* node);

// Whether an expression may be evaluated from `node`: not null, a document
// type or a document fragment.
bool IsValidContextNode(const Node* node);

// XPath's whitespace: space, tab, carriage return and line feed.
bool IsXMLSpace(char16_t c);

// WTF's IsSpaceOrNewline(), which a string's conversion to a number and a
// processing instruction test's target trim: ASCII whitespace, and beyond
// ASCII a character whose bidirectional class is whitespace, such as U+2003.
bool IsSpaceOrNewline(char16_t c);

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_UTIL_H_
