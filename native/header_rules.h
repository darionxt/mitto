// Copyright 2012 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2003, 2006 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2009, 2012 Google Inc. All rights reserved.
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
// The Fetch Standard's rules for a request's method and header lines, as
// Chrome applies them. A Page applies them to what its scripts give fetch(),
// and its Session again to what the Page asks for, since a Page runs a site's
// scripts and may send anything.

#ifndef MITTO_HEADER_RULES_H_
#define MITTO_HEADER_RULES_H_

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "base/containers/span.h"
#include "base/time/time.h"

namespace mitto {

// A token: a header's name, or a method.
// Upstream: net/http/http_util.cc
bool IsHttpToken(std::string_view text);

// Whether `value` can be a header line's value: no NUL, CR or LF.
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc
bool IsValidHeaderValue(std::string_view value);

// `value` without HTTP whitespace at either end.
// Upstream: third_party/blink/renderer/platform/loader/fetch/fetch_utils.cc
std::string_view NormalizeHeaderValue(std::string_view value);

// Whether a script may not set the line `name`: `value`, which the browser
// sets, as net::HttpUtil::IsSafeHeader() says for Chrome.
// Upstream: net/http/http_util.cc
bool IsForbiddenRequestHeader(std::string_view name, std::string_view value);

// Set-Cookie and Set-Cookie2, which a script never reads.
// Upstream: third_party/blink/renderer/platform/loader/fetch/fetch_utils.cc
bool IsForbiddenResponseHeaderName(std::string_view name);

// CONNECT, TRACE and TRACK, which a script never sends, in any case.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsForbiddenMethod(std::string_view method);

// GET, HEAD and POST, which need no CORS preflight.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsCorsSafelistedMethod(std::string_view method);

// Accept, Accept-Language, Content-Language and Content-Type, in any case: the
// only names that a request of mode no-cors takes from a script.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsNoCorsSafelistedHeaderName(std::string_view name);

// Range, which a script may delete from a request of mode no-cors.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsPrivilegedNoCorsHeaderName(std::string_view name);

// Whether a request of mode no-cors takes the line `name`: `value` from a
// script: one of those names, with a value that IsCorsSafelistedHeader()
// passes.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsNoCorsSafelistedHeader(std::string_view name, std::string_view value);

// Whether `media_type` is a CORS-safelisted type, whatever its length:
// application/x-www-form-urlencoded, multipart/form-data or text/plain, with
// no byte that a CORS-safelisted line may not hold, as a beacon's Blob type is
// checked.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsCorsSafelistedContentType(std::string_view media_type);

// Whether the line `name`: `value` needs no CORS preflight, which counts the
// client hints that Chrome adds as safelisted beside the Fetch Standard's
// names.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsCorsSafelistedHeader(std::string_view name, std::string_view value);

// Whether `headers`, each a name and its value, need no CORS preflight. Past
// 1,024 bytes of safelisted values, they do.
// Upstream: third_party/blink/renderer/platform/loader/cors/cors.cc
bool ContainsOnlyCorsSafelistedHeaders(
    base::span<const std::pair<std::string, std::string>> headers);

// The response header names that a script reads of a cross-origin response
// beside those that Access-Control-Expose-Headers names.
// Upstream: services/network/public/cpp/cors/cors.cc
bool IsCorsSafelistedResponseHeaderName(std::string_view name);

// The values of each header line named `name`, joined by commas, as Blink's
// ResourceResponse::HttpHeaderField() joins a header that comes more than
// once. `headers` holds a line feed after each "name: value".
std::string HeaderField(std::string_view headers, std::string_view name);

// What Blink's ParseCacheControlDirectives() finds of a response's
// Cache-Control value, `raw_value`: whether it has the directive no-store,
// and the first max-age and stale-while-revalidate that parse, in seconds,
// which may be negative.
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc
struct CacheControlDirectives {
  bool contains_no_store = false;
  std::optional<base::TimeDelta> max_age;
  std::optional<base::TimeDelta> stale_while_revalidate;
};
CacheControlDirectives ParseCacheControlDirectives(std::string_view raw_value);
// Whether `raw_value` has the directive no-store.
bool CacheControlContainsNoStore(std::string_view raw_value);

// Whether one of the lines of `headers` has a Location to go to, which
// net::HttpResponseHeaders::IsRedirect() wants of a redirect.
bool HasLocation(std::string_view headers);

// Whether a request's line of `name` makes Blink's ResourceRequest
// conditional, as If-Match, If-Modified-Since, If-None-Match, If-Range and
// If-Unmodified-Since do.
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_request.cc
bool IsConditionalHeader(std::string_view name);

// The names that Access-Control-Expose-Headers, whose value is `field`, lets a
// script read of a response to a request of another origin, in lower case, "*"
// among them, which stands for every name of a response without credentials,
// as Blink's ExtractCorsExposedHeaderNamesList() has it.
// Upstream: third_party/blink/renderer/platform/loader/cors/cors.cc
std::set<std::string> CorsExposedHeaderNames(std::string_view field);

// "type/subtype" of `media_type`, up to its first ";", or "," too if
// `accept_comma_separated`, as written, if both are tokens.
// Upstream: net/base/mime_util.cc
std::optional<std::string> ExtractMimeTypeFromMediaType(
    std::string_view media_type,
    bool accept_comma_separated);

}  // namespace mitto

#endif  // MITTO_HEADER_RULES_H_
