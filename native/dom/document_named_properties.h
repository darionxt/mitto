// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The named properties of a window's document: a property of the document's
// wrapper for each of its named items, whose value document[name] gives, as
// Blink's LocalWindowProxy keeps them. Blink writes Document's named getter
// without its bindings, so that reading the document's other properties never
// asks it: the wrapper gets an accessor when an element adds a name, which
// shadows the prototype's property of that name, and loses it once no
// element has the name.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/local_window_proxy.cc

#ifndef MITTO_DOM_DOCUMENT_NAMED_PROPERTIES_H_
#define MITTO_DOM_DOCUMENT_NAMED_PROPERTIES_H_

#include <string>

namespace mitto {

class Document;

// LocalWindowProxy::NamedItemAdded(): gives the wrapper of `document`, if it
// is its window's document, the property of `name`, unless an own property
// that cannot be configured, such as location, is there.
void NamedItemAdded(Document& document, const std::u16string& name);

// NamedItemRemoved(): takes the property of `name` away once the document has
// no such named item.
void NamedItemRemoved(Document& document, const std::u16string& name);

// For a document that has just become its window's, the property of each of
// its named items, in the order in which they came, as Blink gives each as
// an element adds it.
void AddNamedItemProperties(Document& document);

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_NAMED_PROPERTIES_H_
