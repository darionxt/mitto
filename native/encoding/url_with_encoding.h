// Copyright (C) 2004, 2007, 2008, 2011, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2012 Research In Motion Limited. All rights reserved.
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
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
// Resolves a URL that a document gives, such as a script's src, with its query
// in the document's encoding, as the URL Standard has it and Blink's
// KURL(base, relative, encoding) does for Document::CompleteURL(): each
// character of the query that the encoding has becomes its bytes, and one it
// lacks becomes "&#" its code point ";", percent-encoded as "%26%23...%3B".
// The path and the fragment stay UTF-8.
//
// Upstream: third_party/blink/renderer/platform/weborigin/kurl.cc

#ifndef MITTO_ENCODING_URL_WITH_ENCODING_H_
#define MITTO_ENCODING_URL_WITH_ENCODING_H_

#include <string>
#include <string_view>

#include "url/gurl.h"

namespace mitto {

// `relative` resolved against `base`, with the query in `encoding`, a
// canonical name, or in UTF-8 if it is empty, UTF-8 or UTF-16, which the URL
// Standard encodes as UTF-8. An invalid `base`, such as an empty one, counts as
// none, so that only an absolute URL resolves. An invalid GURL if it does not
// resolve.
GURL ResolveUrlWithEncoding(const GURL& base,
                            std::u16string_view relative,
                            std::string_view encoding);

// Blink's KURL(base, relative, encoding): as ResolveUrlWithEncoding(), but for
// a URL that does not resolve, which gives one that is not valid, of the
// canonicalizer's output as far as it got, as KURL keeps it as its string.
GURL ResolveUrlKeepingFailure(const GURL& base,
                              std::u16string_view relative,
                              std::string_view encoding = {});

// What Blink's KURL keeps of `relative` when it does not resolve against
// `base`: the canonicalizer's output as far as it got, which KURL keeps as its
// string while it is not valid, so that a URL such as "//[" is not empty.
// Empty for one that resolves.
std::string UnresolvedUrlSpec(const GURL& base,
                              std::u16string_view relative,
                              std::string_view encoding);

}  // namespace mitto

#endif  // MITTO_ENCODING_URL_WITH_ENCODING_H_
