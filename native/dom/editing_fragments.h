// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2004, 2008 Apple Inc. All rights reserved.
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
// What an edit makes of text and of markup to insert it.
//
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.h
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/html_interchange.h

#ifndef MITTO_DOM_EDITING_FRAGMENTS_H_
#define MITTO_DOM_EDITING_FRAGMENTS_H_

#include <string>

#include "mitto/dom/editing_forward.h"

namespace mitto {

class Document;
class DocumentFragment;
class Node;

// Whether `node` is the `<br>` that stands for the line feed at an end of what
// is inserted, by its class.
bool IsInterchangeNewline(const Node& node);

// `text` as it goes in the place of `context`, which is not null and whose
// document's layout is up to date. It stays one text, with a break for a line
// feed at its end, where only plain text goes or line feeds show. Elsewhere
// each line of several is a paragraph, a copy of the block that `context` is
// in, and tabs and spaces stay by elements and no-break spaces.
DocumentFragment* CreateFragmentFromText(const EphemeralRange& context,
                                         const std::u16string& text);

// What `markup` is in a body, with scripts that never run.
DocumentFragment* CreateFragmentFromMarkup(Document& document,
                                           const std::u16string& markup);

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_FRAGMENTS_H_
