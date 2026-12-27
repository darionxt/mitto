// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
// IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
// OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
// IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
// INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
// NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What XPath reads of a node, as Blink's xpath_util.h has it: its string
// value, and which nodes an expression may start from.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_util.h
// Upstream: third_party/blink/renderer/core/xml/xpath_util.cc

#ifndef MITTO_DOM_XPATH_UTIL_H_
#define MITTO_DOM_XPATH_UTIL_H_

#include <string>
#include <string_view>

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

// WTF's String::SimplifyWhiteSpace(): each run of whitespace becomes one
// space, and none is left at either end.
std::u16string SimplifyWhiteSpace(std::u16string_view text);

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_UTIL_H_
