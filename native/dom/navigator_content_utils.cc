// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011, Google Inc. All rights reserved.
// Copyright (C) 2014, Samsung Electronics. All rights reserved.
// Copyright (C) 2012, Samsung Electronics. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS'' AND
// ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
// LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
// OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
// DAMAGE.
//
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

#include "mitto/dom/navigator_content_utils.h"

#include <algorithm>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/window.h"
#include "mitto/is_potentially_trustworthy.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {
namespace {

// kurl.cc's: an ASCII letter, then letters, digits, ".", "-" and "+", as
// RFC 3986 has a scheme. Both take a char, and Blink gives them each UTF-16
// unit of the scheme, which keeps its low byte: so U+0161 counts as "a" and
// U+0430 as "0", while U+00E9 and U+212A count as no letter.
bool IsSchemeFirstChar(char c) {
  return base::IsAsciiAlpha(c);
}

bool IsSchemeChar(char c) {
  return IsSchemeFirstChar(c) || base::IsAsciiDigit(c) || c == '.' ||
         c == '-' || c == '+';
}

char LowByte(char16_t unit) {
  return static_cast<char>(unit & 0xff);
}

bool IsValidProtocol(std::u16string_view protocol) {
  if (protocol.empty() || !IsSchemeFirstChar(LowByte(protocol[0]))) {
    return false;
  }
  return std::ranges::all_of(protocol.substr(1), [](char16_t unit) {
    return IsSchemeChar(LowByte(unit));
  });
}

// protocol_handler_utils.cc's IsValidCustomHandlerScheme() at
// ProtocolHandlerSecurityLevel::kStrict, of the scheme's UTF-8: "web+" in any
// case and one or more ASCII letters, or a scheme of the safelist in any case.
// `has_custom_scheme_prefix` says whether it starts with "web+".
bool IsValidCustomHandlerScheme(std::string_view scheme,
                                bool& has_custom_scheme_prefix) {
  static constexpr std::string_view kWebPrefix = "web+";
  has_custom_scheme_prefix = base::StartsWith(
      scheme, kWebPrefix, base::CompareCase::INSENSITIVE_ASCII);
  if (has_custom_scheme_prefix) {
    const std::string_view name = scheme.substr(kWebPrefix.size());
    return !name.empty() &&
           std::ranges::all_of(name, &base::IsAsciiAlpha<char>);
  }
  static constexpr std::string_view kProtocolSafelist[] = {
      "bitcoin", "cabal",  "dat",    "did",  "doi",  "dweb", "ethereum",
      "geo",     "hyper",  "im",     "ipfs", "ipns", "irc",  "ircs",
      "magnet",  "mailto", "matrix", "mms",  "news", "nntp", "openpgp4fpr",
      "sip",     "sms",    "smsto",  "ssb",  "ssh",  "tel",  "urn",
      "webcal",  "wtai",   "xmpp"};
  const std::string lower_scheme = base::ToLowerASCII(scheme);
  // payto joins them only with SafelistPaytoToRegisterProtocolHandler, which
  // Chrome 157 has off.
  return std::ranges::contains(kProtocolSafelist, lower_scheme) ||
         lower_scheme == "ftp" || lower_scheme == "ftps" ||
         lower_scheme == "sftp";
}

// VerifyCustomHandlerScheme(): a SecurityError for a scheme that RFC 3986 or
// the safelist refuses. Blink's messages name the whole scheme, twice for one
// that starts with "web+".
bool VerifyCustomHandlerScheme(const std::u16string& scheme,
                               bindings::ExceptionState& exception_state) {
  const std::string scheme_utf8 = base::UTF16ToUTF8(scheme);
  if (!IsValidProtocol(scheme)) {
    exception_state.ThrowDOMException(
        "SecurityError",
        base::StrCat({"The scheme name '", scheme_utf8,
                      "' is not allowed by URI syntax (RFC3986)."}));
    return false;
  }
  bool has_custom_scheme_prefix = false;
  if (IsValidCustomHandlerScheme(scheme_utf8, has_custom_scheme_prefix)) {
    return true;
  }
  exception_state.ThrowDOMException(
      "SecurityError",
      has_custom_scheme_prefix
          ? base::StrCat({"The scheme name '", scheme_utf8,
                          "' is not allowed. Schemes starting with '",
                          scheme_utf8,
                          "' must be followed by one or more ASCII letters."})
          : base::StrCat({"The scheme '", scheme_utf8,
                          "' doesn't belong to the scheme allowlist. Please "
                          "prefix non-allowlisted schemes with the string "
                          "'web+'."}));
  return false;
}

// VerifyCustomHandlerURLSyntax(): a SyntaxError for a URL that does not
// resolve against the window's base URL, which the message names, and then
// for one whose string, as the page gave it, lacks "%s".
bool VerifyCustomHandlerURLSyntax(const Window& window,
                                  const GURL& full_url,
                                  const std::u16string& user_url,
                                  bindings::ExceptionState& exception_state) {
  if (full_url.is_empty() || !full_url.is_valid()) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The custom handler URL created by removing '%s' and "
                      "prepending '",
                      window.BaseUrl().possibly_invalid_spec(),
                      "' is invalid."}));
    return false;
  }
  if (user_url.find(u"%s") == std::u16string::npos) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The url provided ('", base::UTF16ToUTF8(user_url),
                      "') does not contain '%s'."}));
    return false;
  }
  return true;
}

// VerifyCustomHandlerURLSecurity(): a SecurityError for a URL that is not a
// potentially trustworthy http: or https: one (IsAllowedCustomHandlerURL()),
// and then for one that the window's origin may not request: one of another
// origin, whatever document.domain says, or any for an opaque origin.
bool VerifyCustomHandlerURLSecurity(const Window& window,
                                    const GURL& full_url,
                                    bindings::ExceptionState& exception_state) {
  if (!full_url.SchemeIsHTTPOrHTTPS() ||
      !network::IsUrlPotentiallyTrustworthy(full_url)) {
    exception_state.ThrowDOMException(
        "SecurityError", "The scheme of the url provided must be HTTP(S).");
    return false;
  }
  if (!window.GetSecurityOrigin().IsSameOriginWith(full_url)) {
    exception_state.ThrowDOMException(
        "SecurityError",
        "Can only register custom handler in the document's origin.");
    return false;
  }
  return true;
}

}  // namespace

bool VerifyProtocolHandlerArguments(Window* window,
                                    const std::u16string& scheme,
                                    const std::u16string& url,
                                    bindings::ExceptionState& exception_state) {
  if (!window || !window->HasContext()) {
    return false;
  }
  // Blink refuses an isolated-app: origin first, which a Page never has, and
  // Chrome's renderer gives any other web page ProtocolHandlerSecurityLevel's
  // kStrict, which the checks below follow.
  //
  // Per the HTML Standard, the arguments' errors come in their order.
  if (!VerifyCustomHandlerScheme(scheme, exception_state)) {
    return false;
  }
  const GURL full_url = window->CompleteUrl(url);
  return VerifyCustomHandlerURLSyntax(*window, full_url, url,
                                      exception_state) &&
         VerifyCustomHandlerURLSecurity(*window, full_url, exception_state);
}

}  // namespace mitto
