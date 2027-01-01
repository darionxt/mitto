// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc. All
// rights reserved. Copyright (C) 2009, 2010 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2009, 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The markup of a node: the HTML Standard's HTML fragment serialization
// algorithm, which innerHTML and outerHTML read in an HTML document, and the
// DOM Parsing specification's XML serialization, which they read in any other
// document and XMLSerializer reads everywhere, with what Blink escapes and
// how it picks namespace prefixes.
//
// Upstream: third_party/blink/renderer/core/editing/serializers/markup_accumulator.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/markup_formatter.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc

#ifndef MITTO_DOM_MARKUP_SERIALIZER_H_
#define MITTO_DOM_MARKUP_SERIALIZER_H_

#include <set>
#include <string>
#include <string_view>

#include "mitto/bindings/dictionaries.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Node;
class ShadowRoot;

// The shadow roots whose trees a node's markup holds, as Blink's
// ShadowRootInclusion: those named, and any serializable one if
// `any_serializable`.
struct ShadowRootInclusion {
  bool any_serializable = false;
  CPPGC_PLUGIN_IGNORE("The options that name them hold them.")
  std::set<const ShadowRoot*> shadow_roots;
};

// The markup of `node`'s children, as HTML in an HTML document and as XML in
// any other, as Blink's CreateMarkup() picks, with the shadow trees that
// `inclusion` names, each in the template of a declarative shadow root.
std::u16string SerializeChildren(const Node& node,
                                 const ShadowRootInclusion& inclusion = {});

// What getHTML()'s options name.
ShadowRootInclusion ShadowRootInclusionFor(
    const bindings::GetHTMLOptions& options);

// The markup of `node` and its children, picked the same way.
std::u16string SerializeNode(const Node& node);

// The same with each attribute that holds a URL resolved against the document's
// base URL, as Blink's ResolveUrls::kAll: what a drag of a link or an image
// takes along.
std::u16string SerializeNodeResolvingUrls(const Node& node);

// The markup of `node` and its children as XML, whatever its document, as
// XMLSerializer's serializeToString() writes it. An attribute's node gives
// its value.
std::u16string SerializeNodeAsXml(const Node& node);

// An attribute's value as Blink's MarkupFormatter::AppendAttributeValue()
// escapes it: for HTML, or else for XML, which writes tabs and line breaks as
// character references and leaves a no-break space as it is.
std::u16string EscapeAttributeValue(std::u16string_view value, bool for_html);

}  // namespace mitto

#endif  // MITTO_DOM_MARKUP_SERIALIZER_H_
