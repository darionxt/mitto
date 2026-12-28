// Copyright (C) 2011 Google, Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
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
// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright 2016 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the file v8/LICENSE of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/frame/csp/content_security_policy.cc
// Upstream: third_party/blink/renderer/core/frame/csp/csp_directive_list.cc
// Upstream: third_party/blink/renderer/core/frame/csp/csp_source.cc
// Upstream: third_party/blink/renderer/core/frame/csp/source_list_directive.cc
// Upstream: third_party/blink/renderer/core/frame/csp/trusted_types_directive.cc

#include "mitto/dom/content_security_policy.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "base/third_party/icu/icu_utf.h"
#include "crypto/hash.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/script_loader.h"
#include "mitto/dom/security_policy_violation_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/page_messages.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "url/gurl.h"
#include "url/url_util.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-debug.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// Blink's kMaxSampleLength.
constexpr size_t kMaxSampleLength = 40;

// Blink's StringView::StripWhiteSpace(), with IsSpaceOrNewline(): ASCII
// whitespace with the vertical tab, and beyond ASCII each character whose
// bidirectional class is white space.
std::u16string_view StripWhiteSpace(std::u16string_view text) {
  const auto is_space = [](char16_t c) {
    return c <= 0x7F ? c == u' ' || (c >= u'\t' && c <= u'\r')
                     : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
  };
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// Blink's StripURLForUseInReport() for a directive other than frame-src,
// object-src or fenced-frame-src: the scheme of a URL that is not http, https,
// ws or wss, and any other without its fragment and credentials.
std::u16string StripURLForUseInReport(const GURL& url) {
  if (!url.is_valid()) {
    return std::u16string();
  }
  if (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIsWSOrWSS()) {
    return base::UTF8ToUTF16(url.scheme());
  }
  GURL::Replacements stripped;
  stripped.ClearRef();
  stripped.ClearUsername();
  stripped.ClearPassword();
  return base::UTF8ToUTF16(url.ReplaceComponents(stripped).spec());
}

// The sample of a violation, as Blink's
// GatherSecurityPolicyViolationEventData() makes it: the start of the sink's
// name and of the value, apart.
std::u16string ViolationSample(std::u16string_view sample_prefix,
                               std::u16string_view sample) {
  std::u16string result;
  if (!sample_prefix.empty()) {
    result += StripWhiteSpace(sample_prefix).substr(0, kMaxSampleLength);
    result += u'|';
  }
  if (!sample.empty()) {
    result += StripWhiteSpace(sample).substr(0, kMaxSampleLength);
  }
  return result;
}

// The URL of a violation's source file: without its query, as Blink clears
// it, and stripped for the report.
std::u16string SourceFileOf(const GURL& source_url) {
  GURL::Replacements without_query;
  without_query.ClearQuery();
  return StripURLForUseInReport(source_url.ReplaceComponents(without_query));
}

// The options that V8's inspector takes a stack trace with, which Blink's
// CaptureSourceLocation() asks it for: the frames of a context of another
// security token too, such as a frame's initial empty document's, whose script
// the page's runs.
// Upstream: v8/src/inspector/v8-stack-trace-impl.cc
constexpr v8::StackTrace::StackTraceOptions kSourceLocationOptions =
    static_cast<v8::StackTrace::StackTraceOptions>(
        v8::StackTrace::kDetailed |
        v8::StackTrace::kExposeFramesAcrossSecurityOrigins);

// Where the running script is, as Blink's CaptureSourceLocation() takes it of
// the top of its stack: its script's URL, line and column. False without one.
bool SetSourceLocation(bindings::SecurityPolicyViolationEventInit& init) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!isolate || !isolate->InContext()) {
    return false;
  }
  v8::HandleScope scope(isolate);
  const v8::Local<v8::StackTrace> trace =
      v8::StackTrace::CurrentStackTrace(isolate, 1, kSourceLocationOptions);
  if (trace->GetFrameCount() == 0) {
    return false;
  }
  const v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, 0);
  if (frame->GetLineNumber() <= 0) {
    return true;
  }
  std::u16string script_url;
  const v8::Local<v8::String> name = frame->GetScriptNameOrSourceURL();
  if (!name.IsEmpty()) {
    script_url.resize(name->Length());
    name->WriteV2(isolate, 0, name->Length(),
                  reinterpret_cast<uint16_t*>(script_url.data()));
  }
  init.source_file = SourceFileOf(GURL(script_url));
  init.line_number = frame->GetLineNumber();
  init.column_number = frame->GetColumn();
  return true;
}

using network::CSPDirectiveName;
using InlineType = ContentSecurityPolicy::InlineType;

// Blink's StripURLForUseInReport() of a violation of `effective_type`: a
// frame-src or object-src violation of a URL of another origin than `origin`
// shows only its origin, until Blink is more careful about navigations in
// frames (https://crbug.com/633306).
std::u16string StripURLForUseInReport(const url::Origin& origin,
                                      const GURL& url,
                                      CSPDirectiveName effective_type) {
  if (!url.is_valid()) {
    return std::u16string();
  }
  if (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsWSOrWSS()) {
    const bool can_safely_expose_url =
        origin.IsSameOriginWith(url) ||
        (effective_type != CSPDirectiveName::kFrameSrc &&
         effective_type != CSPDirectiveName::kObjectSrc &&
         effective_type != CSPDirectiveName::kFencedFrameSrc);
    if (!can_safely_expose_url) {
      return base::UTF8ToUTF16(url::Origin::Create(url).Serialize());
    }
  }
  return StripURLForUseInReport(url);
}

bool IsReportOnly(const network::ContentSecurityPolicy& csp) {
  return csp.header.type == network::ContentSecurityPolicyType::kReport;
}

// A directive's name, as Blink's GetDirectiveName() gives it.
std::u16string DirectiveName(CSPDirectiveName name) {
  return base::UTF8ToUTF16(network::ToString(name));
}

// KURL::ElidedString(): a URL of more than 1024 characters, its first 511 and
// last 510 around "...".
std::string ElidedString(const GURL& url) {
  const std::string& string = url.possibly_invalid_spec();
  if (string.length() <= 1024) {
    return string;
  }
  return base::StrCat({std::string_view(string).substr(0, 511), "...",
                       std::string_view(string).substr(string.length() - 510)});
}

// The start of the console's message of ReportViolationForCheckSource().
std::string_view CheckSourcePrefix(CSPDirectiveName effective_type) {
  switch (effective_type) {
    case CSPDirectiveName::kBaseURI:
      return "Setting the document's base URI to '";
    case CSPDirectiveName::kConnectSrc:
      return "Connecting to '";
    case CSPDirectiveName::kDefaultSrc:
      // This would occur if we try to fetch content without an explicit
      // destination - i.e. resource hints (prefetch, preconnect).
      return "Fetching content from '";
    case CSPDirectiveName::kFontSrc:
      return "Loading the font '";
    case CSPDirectiveName::kFormAction:
      return "Sending form data to '";
    case CSPDirectiveName::kImgSrc:
      return "Loading the image '";
    case CSPDirectiveName::kManifestSrc:
      return "Loading a manifest from '";
    case CSPDirectiveName::kMediaSrc:
      return "Loading media from  '";
    case CSPDirectiveName::kObjectSrc:
      return "Loading plugin data from '";
    case CSPDirectiveName::kScriptSrc:
    case CSPDirectiveName::kScriptSrcV2:
    case CSPDirectiveName::kScriptSrcAttr:
    case CSPDirectiveName::kScriptSrcElem:
      return "Loading the script '";
    case CSPDirectiveName::kStyleSrc:
    case CSPDirectiveName::kStyleSrcAttr:
    case CSPDirectiveName::kStyleSrcElem:
      return "Loading the stylesheet '";
    case CSPDirectiveName::kWorkerSrc:
      return "Creating a worker from '";
    case CSPDirectiveName::kBlockAllMixedContent:
    case CSPDirectiveName::kChildSrc:
    case CSPDirectiveName::kFencedFrameSrc:
    case CSPDirectiveName::kFrameAncestors:
    case CSPDirectiveName::kFrameSrc:
    case CSPDirectiveName::kReportTo:
    case CSPDirectiveName::kReportURI:
    case CSPDirectiveName::kRequireTrustedTypesFor:
    case CSPDirectiveName::kSandbox:
    case CSPDirectiveName::kTreatAsPublicAddress:
    case CSPDirectiveName::kTrustedTypes:
    case CSPDirectiveName::kUpgradeInsecureRequests:
    case CSPDirectiveName::kUnknown:
      NOTREACHED();
  }
  NOTREACHED();
}

std::string GetRawDirectiveForMessage(const network::ContentSecurityPolicy& csp,
                                      CSPDirectiveName directive_name) {
  const auto raw = csp.raw_directives.find(directive_name);
  return base::StrCat(
      {network::ToString(directive_name), " ",
       raw != csp.raw_directives.end() ? raw->second : std::string()});
}

// Blink's StringUtf8Adaptor, lenient as it is by default: `text` in UTF-8, a
// lone surrogate written as the three bytes of its value.
std::string LenientUtf8(std::u16string_view text) {
  std::string utf8;
  utf8.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    base_icu::UChar32 code_point = text[i];
    if (CBU16_IS_LEAD(code_point) && i + 1 < text.size() &&
        CBU16_IS_TRAIL(text[i + 1])) {
      code_point = CBU16_GET_SUPPLEMENTARY(code_point, text[i + 1]);
      ++i;
    }
    base::WriteUnicodeCharacter(code_point, &utf8);
  }
  return utf8;
}

// The hash that a console message names: of the content in lenient UTF-8, as
// Blink's message gives it, where the policies' hashes take it with lone
// surrogates replaced (FillInCSPHashValues()).
std::string GetSha256String(std::u16string_view content) {
  const std::string utf8_content = LenientUtf8(content);
  return base::StrCat({"sha256-", base::Base64Encode(crypto::hash::Sha256(
                                      base::as_byte_span(utf8_content)))});
}

// https://w3c.github.io/webappsec-csp/#effective-directive-for-inline-check
CSPDirectiveName EffectiveDirectiveForInlineCheck(InlineType inline_type) {
  // 1. Switch on type: [spec text]
  switch (inline_type) {
    // "script":
    // "navigation":
    // 1. Return script-src-elem. [spec text]
    case InlineType::kScript:
    case InlineType::kScriptSpeculationRules:
    case InlineType::kNavigation:
      return CSPDirectiveName::kScriptSrcElem;

    // "script attribute":
    // 1. Return script-src-attr. [spec text]
    case InlineType::kScriptAttribute:
      return CSPDirectiveName::kScriptSrcAttr;

    // "style":
    // 1. Return style-src-elem. [spec text]
    case InlineType::kStyle:
      return CSPDirectiveName::kStyleSrcElem;

    // "style attribute":
    // 1. Return style-src-attr. [spec text]
    case InlineType::kStyleAttribute:
      return CSPDirectiveName::kStyleSrcAttr;
  }
  NOTREACHED();
}

// Blink's CSPOperativeDirective: the directive that applies and its source
// list, null for none.
struct CSPOperativeDirective {
  CSPDirectiveName type = CSPDirectiveName::kUnknown;
  RAW_PTR_EXCLUSION const network::CSPSourceList* source_list = nullptr;
};

CSPOperativeDirective OperativeDirective(
    const network::ContentSecurityPolicy& csp,
    CSPDirectiveName type,
    CSPDirectiveName original_type = CSPDirectiveName::kUnknown) {
  if (type == CSPDirectiveName::kUnknown) {
    return CSPOperativeDirective{CSPDirectiveName::kUnknown, nullptr};
  }

  if (original_type == CSPDirectiveName::kUnknown) {
    original_type = type;
  }

  const auto directive = csp.directives.find(type);

  // If the directive does not exist, rely on the fallback directive.
  return (directive != csp.directives.end())
             ? CSPOperativeDirective{type, &directive->second}
             : OperativeDirective(
                   csp, network::CSPFallbackDirective(type, original_type),
                   original_type);
}

bool IsScriptDirective(CSPDirectiveName directive_type) {
  return (directive_type == CSPDirectiveName::kScriptSrc ||
          directive_type == CSPDirectiveName::kScriptSrcV2 ||
          directive_type == CSPDirectiveName::kScriptSrcAttr ||
          directive_type == CSPDirectiveName::kScriptSrcElem ||
          directive_type == CSPDirectiveName::kDefaultSrc);
}

bool IsStyleDirective(CSPDirectiveName directive_type) {
  return (directive_type == CSPDirectiveName::kStyleSrc ||
          directive_type == CSPDirectiveName::kStyleSrcAttr ||
          directive_type == CSPDirectiveName::kStyleSrcElem ||
          directive_type == CSPDirectiveName::kDefaultSrc);
}

// Blink's renderer matches a URL to a source list on its own, as
// csp_source.cc and source_list_directive.cc have it, where 'self' matches as
// CSPSourceMatchesAsSelf() says, unlike the network service's matcher.

enum class SchemeMatchingResult {
  kNotMatching,
  kMatchingUpgrade,
  kMatchingExact
};

enum class PortMatchingResult {
  kNotMatching,
  kMatchingWildcard,
  kMatchingUpgrade,
  kMatchingExact
};

SchemeMatchingResult SchemeMatches(const network::CSPSource& source,
                                   std::string_view protocol,
                                   std::string_view self_protocol) {
  const std::string_view scheme =
      source.scheme.empty() ? self_protocol : source.scheme;

  if (scheme == protocol) {
    return SchemeMatchingResult::kMatchingExact;
  }

  if ((scheme == "http" && protocol == "https") ||
      (scheme == "ws" && protocol == "wss")) {
    return SchemeMatchingResult::kMatchingUpgrade;
  }

  return SchemeMatchingResult::kNotMatching;
}

bool HostMatches(const network::CSPSource& source, std::string_view host) {
  if (source.is_host_wildcard) {
    if (source.host.empty()) {
      // host-part = "*"
      return true;
    }
    if (host.ends_with(base::StrCat({".", source.host}))) {
      // host-part = "*." 1*host-char *( "." 1*host-char )
      return true;
    }
    return false;
  }
  return source.host == host;
}

bool HostMatches(const network::CSPSource& source, const GURL& url) {
  // Chromium currently has an issue handling non-special URLs. The url.Host()
  // function returns an empty string for them. See
  // crbug.com/40063064 for details.
  //
  // In the future, once non-special URLs are fully supported, we might consider
  // checking the host information for them too.
  //
  // For now, we check `url.IsStandard()` to maintain consistent behavior
  // regardless of the url::StandardCompliantNonSpecialSchemeURLParsing feature
  // state.
  if (!url.IsStandard()) {
    return HostMatches(source, "");
  }
  return HostMatches(source, url.host());
}

bool PathMatches(const network::CSPSource& source, std::string_view url_path) {
  if (source.path.empty() || (source.path == "/" && url_path.empty())) {
    return true;
  }

  // DecodeUrlEscapeSequences(), in UTF-8 or else Latin-1.
  url::UrlEscapeDecoder unescaped(url_path,
                                  url::DecodeUrlMode::kUtf8OrIsomorphic);
  const std::string path = base::UTF16ToUTF8(unescaped.view());

  if (source.path.ends_with('/')) {
    return path.starts_with(source.path);
  }

  return path == source.path;
}

// known_ports.cc's IsDefaultPortForProtocol() and DefaultPortForProtocol().
bool IsDefaultPortForProtocol(int port, std::string_view protocol) {
  if (protocol.empty()) {
    return false;
  }

  switch (port) {
    case 80:
      return protocol == "http" || protocol == "ws";
    case 443:
      return protocol == "https" || protocol == "wss";
    case 21:
      return protocol == "ftp";
  }
  return false;
}

int DefaultPortForProtocol(std::string_view protocol) {
  if (protocol == "http" || protocol == "ws") {
    return 80;
  }
  if (protocol == "https" || protocol == "wss") {
    return 443;
  }
  if (protocol == "ftp") {
    return 21;
  }

  return 0;
}

PortMatchingResult PortMatches(const network::CSPSource& source,
                               std::string_view self_protocol,
                               int port,
                               std::string_view protocol) {
  if (source.is_port_wildcard) {
    return PortMatchingResult::kMatchingWildcard;
  }

  if (port == source.port) {
    if (port == url::PORT_UNSPECIFIED) {
      return PortMatchingResult::kMatchingWildcard;
    }
    return PortMatchingResult::kMatchingExact;
  }

  bool is_scheme_http;  // needed for detecting an upgrade when the port is 0
  is_scheme_http =
      source.scheme.empty() ? "http" == self_protocol : "http" == source.scheme;

  if ((source.port == 80 ||
       ((source.port == url::PORT_UNSPECIFIED || source.port == 443) &&
        is_scheme_http)) &&
      (port == 443 || (port == url::PORT_UNSPECIFIED &&
                       DefaultPortForProtocol(protocol) == 443))) {
    return PortMatchingResult::kMatchingUpgrade;
  }

  if (port == url::PORT_UNSPECIFIED) {
    if (IsDefaultPortForProtocol(source.port, protocol)) {
      return PortMatchingResult::kMatchingExact;
    }
    return PortMatchingResult::kNotMatching;
  }

  if (source.port == url::PORT_UNSPECIFIED) {
    if (IsDefaultPortForProtocol(port, protocol)) {
      return PortMatchingResult::kMatchingExact;
    }
    return PortMatchingResult::kNotMatching;
  }

  return PortMatchingResult::kNotMatching;
}

// Helper inline functions for Port and Scheme MatchingResult enums
bool RequiresUpgrade(const PortMatchingResult result) {
  return result == PortMatchingResult::kMatchingUpgrade;
}
bool RequiresUpgrade(const SchemeMatchingResult result) {
  return result == SchemeMatchingResult::kMatchingUpgrade;
}

bool CanUpgrade(const PortMatchingResult result) {
  return result == PortMatchingResult::kMatchingUpgrade ||
         result == PortMatchingResult::kMatchingWildcard;
}

bool CanUpgrade(const SchemeMatchingResult result) {
  return result == SchemeMatchingResult::kMatchingUpgrade;
}

bool CSPSourceIsSchemeOnly(const network::CSPSource& source) {
  return source.host.empty() && (!source.is_host_wildcard);
}

bool CSPSourceMatches(const network::CSPSource& source,
                      std::string_view self_protocol,
                      const GURL& url,
                      bool followed_redirect) {
  SchemeMatchingResult schemes_match =
      SchemeMatches(source, url.scheme(), self_protocol);
  if (schemes_match == SchemeMatchingResult::kNotMatching) {
    return false;
  }
  if (CSPSourceIsSchemeOnly(source)) {
    return true;
  }
  bool paths_match = followed_redirect || PathMatches(source, url.path());
  PortMatchingResult ports_match =
      PortMatches(source, self_protocol, url.IntPort(), url.scheme());

  // if either the scheme or the port would require an upgrade (e.g. from http
  // to https) then check that both of them can upgrade to ensure that we don't
  // run into situations where we only upgrade the port but not the scheme or
  // viceversa
  if ((RequiresUpgrade(schemes_match) || (RequiresUpgrade(ports_match))) &&
      (!CanUpgrade(schemes_match) || !CanUpgrade(ports_match))) {
    return false;
  }

  return HostMatches(source, url) &&
         ports_match != PortMatchingResult::kNotMatching && paths_match;
}

bool CSPSourceMatchesAsSelf(const network::CSPSource& source, const GURL& url) {
  // https://w3c.github.io/webappsec-csp/#match-url-to-source-expression
  // Step 4.
  const std::string_view protocol = url.scheme();
  SchemeMatchingResult schemes_match =
      SchemeMatches(source, protocol, source.scheme);

  if (protocol == "file" &&
      schemes_match == SchemeMatchingResult::kMatchingExact) {
    // Determining the origin of a file URL is left as an exercise to the reader
    // https://url.spec.whatwg.org/#concept-url-origin. Let's always match file
    // URLs against 'self' delivered from a file. This avoids inconsistencies
    // between file:/// and file://localhost/.
    return true;
  }

  bool hosts_match = HostMatches(source, url);
  PortMatchingResult ports_match =
      PortMatches(source, source.scheme, url.IntPort(), protocol);

  // check if the origin is exactly matching
  if (schemes_match == SchemeMatchingResult::kMatchingExact && hosts_match &&
      (ports_match == PortMatchingResult::kMatchingExact ||
       ports_match == PortMatchingResult::kMatchingWildcard)) {
    return true;
  }

  bool ports_match_or_defaults =
      (ports_match == PortMatchingResult::kMatchingExact ||
       ((IsDefaultPortForProtocol(source.port, source.scheme) ||
         source.port == url::PORT_UNSPECIFIED) &&
        (!url.has_port() ||
         IsDefaultPortForProtocol(url.IntPort(), protocol))));

  return hosts_match && ports_match_or_defaults &&
         (protocol == "https" || protocol == "wss" || source.scheme == "http");
}

bool HasSourceMatchInList(const std::vector<network::CSPSource>& list,
                          std::string_view self_protocol,
                          const GURL& url,
                          bool followed_redirect) {
  for (const network::CSPSource& source : list) {
    if (CSPSourceMatches(source, self_protocol, url, followed_redirect)) {
      return true;
    }
  }
  return false;
}

}  // namespace

network::CSPCheckResult CSPSourceListAllows(
    const network::CSPSourceList& source_list,
    const network::CSPSource& self_source,
    const GURL& url,
    bool followed_redirect) {
  // Wildcards match network schemes ('http', 'https', 'ftp', 'ws', 'wss'), and
  // the scheme of the protected resource:
  // https://w3c.github.io/webappsec-csp/#match-url-to-source-expression. Other
  // schemes, including custom schemes, must be explicitly listed in a source
  // list.
  if (source_list.allow_star) {
    if (url.SchemeIsHTTPOrHTTPS() ||
        (!url.scheme().empty() &&
         base::EqualsCaseInsensitiveASCII(url.scheme(), self_source.scheme))) {
      return network::CSPCheckResult::Allowed();
    }
  }

  if (source_list.allow_self && CSPSourceMatchesAsSelf(self_source, url)) {
    return network::CSPCheckResult::Allowed();
  }

  if (HasSourceMatchInList(source_list.sources, self_source.scheme, url,
                           followed_redirect)) {
    return network::CSPCheckResult::Allowed();
  }

  if (source_list.allow_star) {
    if (url.SchemeIs("ws") || url.SchemeIs("wss")) {
      return network::CSPCheckResult::AllowedOnlyIfWildcardMatchesWs();
    }
  }

  return network::CSPCheckResult::Blocked();
}

namespace {

bool CSPSourceListAllowNonce(const network::CSPSourceList& source_list,
                             std::u16string_view nonce) {
  const std::u16string_view nonce_stripped = StripWhiteSpace(nonce);
  return !nonce_stripped.empty() &&
         std::ranges::find(source_list.nonces,
                           base::UTF16ToUTF8(nonce_stripped)) !=
             source_list.nonces.end();
}

bool CSPSourceListAllowHash(const network::CSPSourceList& source_list,
                            const network::IntegrityMetadata& hash_value) {
  return std::ranges::find(source_list.hashes, hash_value) !=
         source_list.hashes.end();
}

bool CSPSourceListIsHashOrNoncePresent(
    const network::CSPSourceList& source_list) {
  return !source_list.nonces.empty() || !source_list.hashes.empty();
}

bool CSPSourceListIsEvalHashPresent(const network::CSPSourceList& source_list) {
  return !source_list.eval_hashes.empty();
}

bool CSPSourceListAllowAllInline(CSPDirectiveName directive_type,
                                 InlineType inline_type,
                                 const network::CSPSourceList& source_list) {
  if (!IsScriptDirective(directive_type) && !IsStyleDirective(directive_type)) {
    return false;
  }

  bool allow_inline = source_list.allow_inline;
  if (inline_type == InlineType::kScriptSpeculationRules) {
    allow_inline |= source_list.allow_inline_speculation_rules;
  }

  return allow_inline && !CSPSourceListIsHashOrNoncePresent(source_list) &&
         (!IsScriptDirective(directive_type) || !source_list.allow_dynamic);
}

bool CheckAllowEval(const network::CSPSourceList* directive) {
  // unsafe-eval is ignored if eval hashes are present.
  return !directive ||
         (!CSPSourceListIsEvalHashPresent(*directive) && directive->allow_eval);
}

// SupportsWasmEval() is false for a page: only an extension's scheme has
// 'wasm-eval'.
bool CheckWasmEval(const network::ContentSecurityPolicy& csp) {
  const network::CSPSourceList* directive =
      OperativeDirective(csp, CSPDirectiveName::kScriptSrc).source_list;
  return !directive || directive->allow_eval ||
         directive->allow_wasm_unsafe_eval;
}

bool CheckTrustedTypesEval(const network::ContentSecurityPolicy& csp) {
  const network::CSPSourceList* directive =
      OperativeDirective(csp, CSPDirectiveName::kScriptSrc).source_list;
  return directive && directive->allow_trusted_types_eval;
}

bool CheckHash(const network::CSPSourceList* directive,
               const network::IntegrityMetadata& hash_value) {
  return !directive || CSPSourceListAllowHash(*directive, hash_value);
}

bool CheckUnsafeHashesAllowed(const network::CSPSourceList* directive) {
  return !directive || directive->allow_unsafe_hashes;
}

bool CheckUnsafeHashesAllowed(InlineType inline_type,
                              const network::CSPSourceList* directive) {
  switch (inline_type) {
    case InlineType::kNavigation:
    case InlineType::kScriptAttribute:
    case InlineType::kStyleAttribute:
      return CheckUnsafeHashesAllowed(directive);

    case InlineType::kScript:
    case InlineType::kScriptSpeculationRules:
    case InlineType::kStyle:
      return true;
  }
  NOTREACHED();
}

bool CheckDynamic(const network::CSPSourceList* directive,
                  CSPDirectiveName effective_type) {
  // 'strict-dynamic' only applies to scripts
  if (effective_type != CSPDirectiveName::kScriptSrc &&
      effective_type != CSPDirectiveName::kScriptSrcV2 &&
      effective_type != CSPDirectiveName::kScriptSrcAttr &&
      effective_type != CSPDirectiveName::kScriptSrcElem &&
      effective_type != CSPDirectiveName::kWorkerSrc) {
    return false;
  }
  return !directive || directive->allow_dynamic;
}

bool IsMatchingNoncePresent(const network::CSPSourceList* directive,
                            std::u16string_view nonce) {
  return directive && CSPSourceListAllowNonce(*directive, nonce);
}

bool CSPDirectiveListAllowHash(const network::ContentSecurityPolicy& csp,
                               const network::IntegrityMetadata& hash_value,
                               InlineType inline_type) {
  const CSPDirectiveName directive_type =
      EffectiveDirectiveForInlineCheck(inline_type);
  const network::CSPSourceList* operative_directive =
      OperativeDirective(csp, directive_type).source_list;

  // https://w3c.github.io/webappsec-csp/#match-element-to-source-list
  // Step 5. If type is "script" or "style", or unsafe-hashes flag is true:
  // [spec text]
  return CheckUnsafeHashesAllowed(inline_type, operative_directive) &&
         CheckHash(operative_directive, hash_value);
}

bool CSPDirectiveListAllowDynamic(const network::ContentSecurityPolicy& csp,
                                  CSPDirectiveName directive_type) {
  return CheckDynamic(OperativeDirective(csp, directive_type).source_list,
                      directive_type);
}

bool AreAllMatchingIntegrityChecksPresent(
    const network::CSPSourceList* directive,
    const IntegrityMetadataSet& integrity_metadata) {
  if (!directive || integrity_metadata.empty()) {
    return false;
  }

  // The algorithms of an integrity attribute and of a source list are named
  // alike.
  const auto allows = [directive](const IntegrityMetadata& hash) {
    return CSPSourceListAllowHash(
        *directive,
        network::IntegrityMetadata(
            static_cast<network::IntegrityAlgorithm>(hash.algorithm),
            hash.value));
  };
  // Check that all hashes present in the integrity metadata are allowed
  // by the relevant policy:
  for (const IntegrityMetadata& hash : integrity_metadata.hashes) {
    // All integrity hashes must be listed in the CSP.
    if (!allows(hash)) {
      return false;
    }
  }

  // Now check that all public keys present in the integrity metadata are
  // allowed by the relevant policy:
  for (const IntegrityMetadata& key : integrity_metadata.public_keys) {
    // All integrity hashes must be listed in the CSP.
    if (!allows(key)) {
      return false;
    }
  }

  return true;
}

bool AllowDynamicWorker(const network::ContentSecurityPolicy& csp) {
  const network::CSPSourceList* worker_src =
      OperativeDirective(csp, CSPDirectiveName::kWorkerSrc).source_list;
  return CheckDynamic(worker_src, CSPDirectiveName::kWorkerSrc);
}

bool CheckHeaderTypeMatches(
    ContentSecurityPolicy::CheckHeaderType check_header_type,
    ContentSecurityPolicy::ReportingDisposition reporting_disposition,
    network::ContentSecurityPolicyType header_type) {
  using CheckHeaderType = ContentSecurityPolicy::CheckHeaderType;
  switch (reporting_disposition) {
    case ContentSecurityPolicy::ReportingDisposition::kSuppressReporting:
      switch (check_header_type) {
        case CheckHeaderType::kCheckReportOnly:
          return false;
        case CheckHeaderType::kCheckAll:
        case CheckHeaderType::kCheckEnforce:
          return header_type == network::ContentSecurityPolicyType::kEnforce;
      }
    case ContentSecurityPolicy::ReportingDisposition::kReport:
      switch (check_header_type) {
        case CheckHeaderType::kCheckAll:
          return true;
        case CheckHeaderType::kCheckReportOnly:
          return header_type == network::ContentSecurityPolicyType::kReport;
        case CheckHeaderType::kCheckEnforce:
          return header_type == network::ContentSecurityPolicyType::kEnforce;
      }
  }
  NOTREACHED();
}

// GetDirectiveTypeFromRequestContextType(), of the contexts of a Page's
// requests. AllowRequest() holds a prefetch to every directive before its
// default-src.
std::optional<CSPDirectiveName> GetDirectiveTypeFromRequestContextType(
    ContentSecurityPolicy::RequestContext context) {
  using RequestContext = ContentSecurityPolicy::RequestContext;
  switch (context) {
    case RequestContext::kBeacon:
    case RequestContext::kEventSource:
    case RequestContext::kFetch:
    case RequestContext::kJson:
    case RequestContext::kPing:
    case RequestContext::kSubresource:
    case RequestContext::kText:
    case RequestContext::kXmlHttpRequest:
      return CSPDirectiveName::kConnectSrc;

    case RequestContext::kEmbed:
    case RequestContext::kObject:
      return CSPDirectiveName::kObjectSrc;

    case RequestContext::kFavicon:
    case RequestContext::kImage:
    case RequestContext::kImageSet:
      return CSPDirectiveName::kImgSrc;

    case RequestContext::kFont:
      return CSPDirectiveName::kFontSrc;

    case RequestContext::kScript:
    case RequestContext::kXslt:
      return CSPDirectiveName::kScriptSrcElem;

    case RequestContext::kWorker:
      return CSPDirectiveName::kWorkerSrc;

    case RequestContext::kStyle:
      return CSPDirectiveName::kStyleSrcElem;

    case RequestContext::kPrefetch:
      return CSPDirectiveName::kDefaultSrc;

    case RequestContext::kTrack:
      return CSPDirectiveName::kMediaSrc;
  }
  NOTREACHED();
}

bool CSPDirectiveListShouldCheckEval(
    const network::ContentSecurityPolicy& csp) {
  return !CheckAllowEval(
      OperativeDirective(csp, CSPDirectiveName::kScriptSrc).source_list);
}

bool CSPDirectiveListRequiresTrustedTypes(
    const network::ContentSecurityPolicy& csp) {
  // Do we have "require-trusted-types-for 'script'", enforcing or not?
  return csp.require_trusted_types_for ==
         network::CSPRequireTrustedTypesFor::kScript;
}

// CSPDirectiveListShouldDisableEval(), as Chrome 157 has it with CSPHashesV1
// off, which leaves eval hashes unmatched.
bool CSPDirectiveListShouldDisableEval(
    const network::ContentSecurityPolicy& csp,
    std::u16string& error_message) {
  const CSPOperativeDirective directive =
      OperativeDirective(csp, CSPDirectiveName::kScriptSrc);
  if (!CheckAllowEval(directive.source_list)) {
    error_message = base::UTF8ToUTF16(base::StrCat(
        {"Evaluating a string as JavaScript violates the following Content "
         "Security Policy directive because 'unsafe-eval' is not an allowed "
         "source of script: ",
         GetRawDirectiveForMessage(csp, directive.type), "\".\n"}));
    return true;
  } else if (CSPDirectiveListRequiresTrustedTypes(csp)) {
    error_message =
        u"Evaluating a string as JavaScript violates this document's Trusted "
        u"Type assignment requirements.";
    return true;
  }
  return false;
}

bool CSPDirectiveListShouldDisableWasmEval(
    const network::ContentSecurityPolicy& csp,
    std::u16string& error_message) {
  if (CheckWasmEval(csp)) {
    return false;
  }
  const CSPOperativeDirective directive =
      OperativeDirective(csp, CSPDirectiveName::kScriptSrc);
  error_message = base::UTF8ToUTF16(base::StrCat(
      {"Compiling or instantiating WebAssembly module violates the following "
       "Content Security policy directive because 'unsafe-eval' is not an "
       "allowed source of script in the following Content Security Policy "
       "directive: \"",
       GetRawDirectiveForMessage(csp, directive.type), "\"."}));
  return true;
}

// FillInCSPHashValues(): the digests of `source` in UTF-8, its lone
// surrogates replaced, by each algorithm that a policy's hashes use.
std::vector<network::IntegrityMetadata> FillInCSPHashValues(
    std::u16string_view source,
    const std::set<network::IntegrityAlgorithm>& hash_algorithms_used) {
  std::vector<network::IntegrityMetadata> csp_hash_values;
  // Only bother normalizing the source/computing digests if there are any
  // checks to be done.
  if (hash_algorithms_used.empty()) {
    return csp_hash_values;
  }
  const std::string utf8_source = base::UTF16ToUTF8(source);
  static constexpr struct {
    network::IntegrityAlgorithm csp_hash_algorithm;
    crypto::hash::HashKind algorithm;
  } kAlgorithmMap[] = {
      {network::IntegrityAlgorithm::kSha256, crypto::hash::kSha256},
      {network::IntegrityAlgorithm::kSha384, crypto::hash::kSha384},
      {network::IntegrityAlgorithm::kSha512, crypto::hash::kSha512}};
  for (const auto& algorithm_map : kAlgorithmMap) {
    if (hash_algorithms_used.contains(algorithm_map.csp_hash_algorithm)) {
      csp_hash_values.emplace_back(
          algorithm_map.csp_hash_algorithm,
          crypto::hash::Hash(algorithm_map.algorithm,
                             base::as_byte_span(utf8_source)));
    }
  }
  return csp_hash_values;
}

bool IsNotPolicyNameChar(char16_t c) {
  // This implements the negation of one char of tt-policy-name from
  // https://w3c.github.io/trusted-types/dist/spec/#trusted-types-csp-directive
  bool is_name_char = base::IsAsciiAlphaNumeric(c) || c == '-' || c == '#' ||
                      c == '=' || c == '_' || c == '/' || c == '@' ||
                      c == '.' || c == '%';
  return !is_name_char;
}

bool IsPolicyName(std::u16string_view name) {
  // This implements tt-policy-name from
  // https://w3c.github.io/trusted-types/dist/spec/#trusted-types-csp-directive
  return std::ranges::none_of(name, &IsNotPolicyNameChar);
}

bool CSPTrustedTypesAllows(
    const network::CSPTrustedTypes& trusted_types,
    std::u16string_view value,
    bool is_duplicate,
    ContentSecurityPolicy::AllowTrustedTypePolicyDetails& violation_details) {
  using Details = ContentSecurityPolicy::AllowTrustedTypePolicyDetails;
  if (is_duplicate && !trusted_types.allow_duplicates) {
    violation_details = Details::kDisallowedDuplicateName;
  } else if (is_duplicate && value == u"default") {
    violation_details = Details::kDisallowedDuplicateName;
  } else if (!IsPolicyName(value)) {
    violation_details = Details::kDisallowedName;
  } else if (!(trusted_types.allow_any ||
               std::ranges::find(trusted_types.list,
                                 base::UTF16ToASCII(value)) !=
                   trusted_types.list.end())) {
    violation_details = Details::kDisallowedName;
  } else {
    violation_details = Details::kAllowed;
  }
  return violation_details == Details::kAllowed;
}

}  // namespace

ContentSecurityPolicy::ContentSecurityPolicy() = default;
ContentSecurityPolicy::~ContentSecurityPolicy() = default;

void ContentSecurityPolicy::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(delegate_);
}

void ContentSecurityPolicy::BindToDelegate(ExecutionContext& context) {
  delegate_ = &context;
  // ApplyPolicySideEffectsToDelegate(): the insecure request policy, and what
  // was kept goes to the console.
  ApplyInsecureRequestPolicyToDelegate();
  for (std::string& message : std::exchange(console_messages_, {})) {
    delegate_->AddConsoleMessage(ConsoleLevel::kError, std::move(message));
  }
  UpdateCodeGenerationOfDelegate();
}

void ContentSecurityPolicy::AddPolicies(
    std::vector<network::ContentSecurityPolicy> policies) {
  for (network::ContentSecurityPolicy& policy : policies) {
    ComputeInternalStateForParsedPolicy(policy);
    // What the parser found wrong goes to the console. A message that quotes
    // bytes of a header line that are not UTF-8 is the empty string, as
    // Blink's String::FromUTF8() makes it of the network service's.
    for (const std::string& message : policy.parsing_errors) {
      LogToConsole(base::IsStringUTF8AllowingNoncharacters(message)
                       ? message
                       : std::string());
    }
    policies_.push_back(std::move(policy));
  }
  ApplyInsecureRequestPolicyToDelegate();
  UpdateCodeGenerationOfDelegate();
}

void ContentSecurityPolicy::ReportMixedContent(const GURL& blocked_url) {
  if (!delegate_) {
    return;
  }
  const std::u16string blocked_uri =
      StripURLForUseInReport(delegate_->GetSecurityOrigin(), blocked_url,
                             CSPDirectiveName::kBlockAllMixedContent);
  const std::u16string directive =
      DirectiveName(CSPDirectiveName::kBlockAllMixedContent);
  for (const network::ContentSecurityPolicy& policy : policies_) {
    if (policy.block_all_mixed_content) {
      ReportViolation(policy, {.directive = directive,
                               .blocked_uri = blocked_uri,
                               .log_to_console = false});
    }
  }
}

void ContentSecurityPolicy::ApplyInsecureRequestPolicyToDelegate() {
  if (!delegate_ || delegate_->GetContentSecurityPolicy() != this) {
    return;
  }
  delegate_->ApplyInsecureRequestPolicy(insecure_request_policy_);
}

void ContentSecurityPolicy::ReportReportOnlyInMeta(std::u16string_view header) {
  LogToConsole(base::StrCat({"The report-only Content Security Policy '",
                             base::UTF16ToUTF8(header),
                             "' was delivered via a <meta> element, which is "
                             "disallowed. The policy has been ignored."}));
}

void ContentSecurityPolicy::ReportMetaOutsideHead(std::u16string_view header) {
  LogToConsole(
      base::StrCat({"The Content Security Policy '", base::UTF16ToUTF8(header),
                    "' was delivered via a <meta> element outside the "
                    "document's <head>, which is disallowed. The policy has "
                    "been ignored."}));
}

void ContentSecurityPolicy::LogToConsole(std::string message) {
  if (delegate_) {
    delegate_->AddConsoleMessage(ConsoleLevel::kError, std::move(message));
  } else {
    console_messages_.push_back(std::move(message));
  }
}

void ContentSecurityPolicy::LogInfoToConsole(std::string message) {
  if (delegate_) {
    delegate_->AddConsoleMessage(ConsoleLevel::kInfo, std::move(message));
  }
}

bool ContentSecurityPolicy::ShouldCheckEval() const {
  return should_check_eval_ || TrustedTypesRequired();
}

std::u16string ContentSecurityPolicy::EvalDisabledErrorMessage() const {
  return disable_eval_error_message_.value_or(std::u16string());
}

std::u16string ContentSecurityPolicy::WasmEvalDisabledErrorMessage() const {
  return disable_wasm_eval_error_message_.value_or(std::u16string());
}

void ContentSecurityPolicy::UpdateCodeGenerationOfDelegate() {
  if (!delegate_ || delegate_->GetContentSecurityPolicy() != this) {
    return;
  }
  delegate_->SetCodeGenerationFromStrings(!ShouldCheckEval(),
                                          EvalDisabledErrorMessage(),
                                          WasmEvalDisabledErrorMessage());
}

bool ContentSecurityPolicy::AllowTrustedTypeAssignmentFailure(
    std::string_view message,
    std::u16string_view sample,
    std::u16string_view sample_prefix) {
  bool allow = true;
  for (const network::ContentSecurityPolicy& policy : policies_) {
    // CSPDirectiveListAllowTrustedTypeAssignmentFailure().
    if (policy.require_trusted_types_for !=
        network::CSPRequireTrustedTypesFor::kScript) {
      continue;
    }
    ReportViolation(policy, {.directive = u"require-trusted-types-for",
                             .blocked_uri = u"trusted-types-sink",
                             .console_message = message,
                             .sample = sample,
                             .sample_prefix = sample_prefix});
    allow &= policy.header.type == network::ContentSecurityPolicyType::kReport;
  }
  return allow;
}

bool ContentSecurityPolicy::AllowTrustedTypePolicy(
    std::u16string_view policy_name,
    bool is_duplicate,
    AllowTrustedTypePolicyDetails& violation_details) {
  bool is_allowed = true;
  violation_details = AllowTrustedTypePolicyDetails::kAllowed;
  for (const network::ContentSecurityPolicy& policy : policies_) {
    auto new_violation_details = AllowTrustedTypePolicyDetails::kAllowed;
    bool new_allowed = CSPDirectiveListAllowTrustedTypePolicy(
        policy, policy_name, is_duplicate, new_violation_details);
    // Report the first violation that is enforced.
    // If there is none, report the first violation that is report-only.
    if ((is_allowed && !new_allowed) ||
        violation_details == AllowTrustedTypePolicyDetails::kAllowed) {
      violation_details = new_violation_details;
    }
    is_allowed &= new_allowed;
  }
  return is_allowed;
}

bool ContentSecurityPolicy::CSPDirectiveListAllowTrustedTypePolicy(
    const network::ContentSecurityPolicy& policy,
    std::u16string_view policy_name,
    bool is_duplicate,
    AllowTrustedTypePolicyDetails& violation_details) {
  if (!policy.trusted_types ||
      CSPTrustedTypesAllows(*policy.trusted_types, policy_name, is_duplicate,
                            violation_details)) {
    return true;
  }
  // GetRawDirectiveForMessage().
  const auto raw =
      policy.raw_directives.find(network::CSPDirectiveName::kTrustedTypes);
  const std::string raw_directive = base::StrCat(
      {"trusted-types ",
       raw != policy.raw_directives.end() ? raw->second : std::string()});
  const std::string name = base::UTF16ToUTF8(policy_name);
  const std::string message =
      (violation_details ==
       AllowTrustedTypePolicyDetails::kDisallowedDuplicateName)
          ? base::StrCat(
                {"Creating a TrustedTypePolicy named '", name,
                 "' violates the following Content Security Policy "
                 "directive because a TrustedTypePolicy with that name "
                 "already exists and the directive does not contain"
                 "'allow-duplicates': \"",
                 raw_directive, "\"."})
          : base::StrCat({"Creating a TrustedTypePolicy named '", name,
                          "' violates the following Content Security policy "
                          "directive: \"",
                          raw_directive, "\"."});
  ReportViolation(policy, {.directive = u"trusted-types",
                           .blocked_uri = u"trusted-types-policy",
                           .console_message = message,
                           .sample = policy_name});
  return policy.header.type == network::ContentSecurityPolicyType::kReport;
}

void ContentSecurityPolicy::ReportViolation(
    const network::ContentSecurityPolicy& policy,
    const Violation& violation) {
  const bool report_only = IsReportOnly(policy);
  if (!delegate_) {
    return;
  }
  if (violation.log_to_console) {
    delegate_->AddConsoleMessage(
        report_only ? ConsoleLevel::kInfo : ConsoleLevel::kError,
        base::StrCat({violation.console_message,
                      report_only
                          ? " The policy is report-only, so the violation has "
                            "been logged but no further action has been taken."
                          : " The action has been blocked."}));
  }
  // GatherSecurityPolicyViolationEventData().
  bindings::SecurityPolicyViolationEventInit init;
  init.document_uri = StripURLForUseInReport(GURL(delegate_->Url()));
  init.blocked_uri = std::u16string(violation.blocked_uri);
  init.violated_directive = std::u16string(violation.directive);
  init.effective_directive = std::u16string(violation.directive);
  // A header line of bytes that are not UTF-8 gives the empty string, as
  // Blink's WebString::FromUTF8() of the network service's.
  init.original_policy =
      base::IsStringUTF8AllowingNoncharacters(policy.header.header_value)
          ? base::UTF8ToUTF16(policy.header.header_value)
          : std::u16string();
  init.disposition = report_only ? u"report" : u"enforce";
  init.status_code = 0;
  if (delegate_->IsWindow()) {
    if (Document* const document =
            static_cast<Window*>(delegate_.Get())->Document()) {
      init.referrer = document->Referrer();
      init.status_code = static_cast<uint16_t>(document->HttpStatusCode());
    }
  }
  // CaptureSourceLocation(): the running script's place, or else where the
  // inline content is, or for a violation of none, such as a URL's, where a
  // window's document's parser is, as ExecutionContextCSPDelegate's
  // GetSourceLocation() gives it. A violation that the browser found names
  // the place that it took.
  if (const network::SourceLocation* const location =
          violation.browser_location) {
    if (location->line > 0) {
      init.source_file = SourceFileOf(GURL(location->url));
      init.line_number = location->line;
      init.column_number = location->column;
    }
  } else if (!SetSourceLocation(init)) {
    if (violation.location) {
      if (violation.location->line > 0) {
        init.source_file = SourceFileOf(GURL(violation.location->url));
        init.line_number = violation.location->line;
        init.column_number = violation.location->column;
      }
    } else if (delegate_->IsWindow()) {
      if (Document* const document =
              static_cast<Window*>(delegate_.Get())->Document()) {
        if (const std::optional<MarkupPosition> position =
                document->ParsingLinePosition()) {
          init.source_file = SourceFileOf(GURL(document->UrlForBinding()));
          init.line_number = position->line + 1;
          init.column_number = position->column + 1;
        }
      }
    }
  }
  init.sample = ViolationSample(violation.sample_prefix, violation.sample);
  // GatherSecurityPolicyViolationEventData() strips the source file as it
  // strips the blocked URL, for the effective directive: of another origin, to
  // its origin alone under frame-src or object-src.
  // A source file of another scheme than the network's is its scheme alone
  // already.
  if (const GURL source_file(init.source_file);
      (source_file.SchemeIsHTTPOrHTTPS() || source_file.SchemeIsWSOrWSS()) &&
      (violation.directive == u"frame-src" ||
       violation.directive == u"object-src" ||
       violation.directive == u"fenced-frame-src")) {
    init.source_file = StripURLForUseInReport(
        delegate_->GetSecurityOrigin(), source_file,
        violation.directive == u"object-src" ? CSPDirectiveName::kObjectSrc
                                             : CSPDirectiveName::kFrameSrc);
  }
  // A worker's outside settings, its creator's policies over its top-level
  // module graph, fire no event, as Blink's OutsideSettingsCSPDelegate
  // dispatches one only behind
  // DispatchWorkerCSPViolationEventForModuleGraphFetching, experimental in
  // Chrome 157.
  if (!delegate_->IsWindow() && delegate_->GetContentSecurityPolicy() != this) {
    return;
  }
  // ExecutionContextCSPDelegate::DispatchViolationEvent(): from a networking
  // task, at the element while it is in the window's document, or else at the
  // document or the worker.
  PostTaskInContext(
      delegate_.Get(), TaskType::kNetworking,
      base::BindOnce(
          [](cppgc::WeakPersistent<ExecutionContext> context,
             cppgc::Persistent<Element> element,
             bindings::SecurityPolicyViolationEventInit init) {
            if (!context) {
              return;
            }
            Document* const document =
                context->IsWindow()
                    ? static_cast<Window*>(context.Get())->Document()
                    : nullptr;
            EventTarget* target = context->IsWindow()
                                      ? static_cast<EventTarget*>(document)
                                      : context->ErrorEventTarget();
            if (element && document && element->IsConnected() &&
                &element->GetDocument() == document) {
              target = element.Get();
            }
            if (!target) {
              return;
            }
            SecurityPolicyViolationEvent* const event =
                SecurityPolicyViolationEvent::Create(u"securitypolicyviolation",
                                                     init);
            event->SetTrusted(true);
            target->DispatchEvent(event);
          },
          cppgc::WeakPersistent<ExecutionContext>(delegate_.Get()),
          cppgc::Persistent<Element>(violation.element), std::move(init)));
}

// static
bool ContentSecurityPolicy::IsScriptInlineType(InlineType inline_type) {
  switch (inline_type) {
    case InlineType::kNavigation:
    case InlineType::kScriptSpeculationRules:
    case InlineType::kScriptAttribute:
    case InlineType::kScript:
      return true;

    case InlineType::kStyleAttribute:
    case InlineType::kStyle:
      return false;
  }
  NOTREACHED();
}

// static
bool ContentSecurityPolicy::ContainsDanglingMarkupSignal(
    std::u16string_view attribute_name,
    std::u16string_view attribute_value) {
  const auto contains_signal = [](std::u16string_view text) {
    for (const std::u16string_view signal : {u"<script", u"<style", u"<link"}) {
      if (std::ranges::search(text, signal, [](char16_t a, char16_t b) {
            return base::ToLowerASCII(a) == b;
          }).begin() != text.end()) {
        return true;
      }
    }
    return false;
  };
  return contains_signal(attribute_name) || contains_signal(attribute_value);
}

// static
bool ContentSecurityPolicy::IsNonceableElement(const Element& element) {
  if (element.Nonce().empty()) {
    return false;
  }

  bool nonceable = true;

  // To prevent an attacker from hijacking an existing nonce via a dangling
  // markup injection, we walk through the attributes of each nonced script
  // element: if their names or values contain "<script", "<style", or "<link",
  // we won't apply the nonce when loading script.
  //
  // See http://blog.innerht.ml/csp-2015/#danglingmarkupinjection for an example
  // of the kind of attack this is aimed at mitigating.

  if (element.HasDuplicateAttribute()) {
    nonceable = false;
  }

  if (nonceable) {
    for (const Element::Attribute& attribute : element.attributes()) {
      if (ContainsDanglingMarkupSignal(attribute.name.local_name,
                                       attribute.value)) {
        nonceable = false;
        break;
      }
    }
  }

  return nonceable;
}

// https://w3c.github.io/webappsec-csp/#should-block-inline
bool ContentSecurityPolicy::AllowInline(InlineType inline_type,
                                        Element* element,
                                        std::u16string_view content,
                                        std::u16string_view nonce,
                                        const ContextLocation& location,
                                        ReportingDisposition reporting) {
  // Without policies everything is allowed, and the content needs no hashing,
  // so the parser's style attributes and inline content cost nothing more.
  if (policies_.empty()) {
    return true;
  }
  const std::vector<network::IntegrityMetadata> csp_hash_values =
      FillInCSPHashValues(content, hash_algorithms_used_);

  // Step 2. Let result be "Allowed". [spec text]
  bool is_allowed = true;

  // Step 3. For each policy in element's Document's global object's CSP list:
  // [spec text]
  for (const network::ContentSecurityPolicy& policy : policies_) {
    // May be allowed by hash, if 'unsafe-hashes' is present in a policy.
    // Check against the digest of the |content| and also check whether inline
    // script is allowed.
    const bool allowed_by_hash = std::ranges::any_of(
        csp_hash_values, [&](const network::IntegrityMetadata& hash_value) {
          return CSPDirectiveListAllowHash(policy, hash_value, inline_type);
        });
    is_allowed &= allowed_by_hash || CSPDirectiveListAllowInline(
                                         policy, inline_type, element, content,
                                         nonce, location, reporting);
  }

  return is_allowed;
}

bool ContentSecurityPolicy::CSPDirectiveListAllowInline(
    const network::ContentSecurityPolicy& policy,
    InlineType inline_type,
    Element* element,
    std::u16string_view content,
    std::u16string_view nonce,
    const ContextLocation& location,
    ReportingDisposition reporting) {
  const CSPDirectiveName type = EffectiveDirectiveForInlineCheck(inline_type);

  const CSPOperativeDirective directive = OperativeDirective(policy, type);
  if (IsMatchingNoncePresent(directive.source_list, nonce)) {
    return true;
  }

  if (element && element->HasHTMLTagName(u"script") &&
      (inline_type == InlineType::kScript ||
       inline_type == InlineType::kScriptSpeculationRules) &&
      !static_cast<HTMLScriptElement*>(element)->Loader().IsParserInserted() &&
      CSPDirectiveListAllowDynamic(policy, type)) {
    return true;
  }
  if (reporting == ReportingDisposition::kReport) {
    return CheckInlineAndReportViolation(policy, directive.type,
                                         directive.source_list, element,
                                         content, location, inline_type, type);
  }

  // Blink lets a policy that only reports refuse here, where nothing goes by
  // the answer.
  return IsReportOnly(policy) || !directive.source_list ||
         CSPSourceListAllowAllInline(directive.type, inline_type,
                                     *directive.source_list);
}

bool ContentSecurityPolicy::CheckInlineAndReportViolation(
    const network::ContentSecurityPolicy& policy,
    CSPDirectiveName directive_type,
    const network::CSPSourceList* source_list,
    Element* element,
    std::u16string_view source,
    const ContextLocation& location,
    InlineType inline_type,
    CSPDirectiveName effective_type) {
  if (!source_list ||
      CSPSourceListAllowAllInline(directive_type, inline_type, *source_list)) {
    return true;
  }

  const bool is_script = IsScriptInlineType(inline_type);

  std::string_view console_message;
  switch (inline_type) {
    case InlineType::kNavigation:
      console_message = "Running the JavaScript URL";
      break;

    case InlineType::kScriptSpeculationRules:
      console_message = "Applying inline speculation rules";
      break;

    case InlineType::kScriptAttribute:
      console_message = "Executing inline event handler";
      break;

    case InlineType::kScript:
      console_message = "Executing inline script";
      break;

    case InlineType::kStyleAttribute:
    case InlineType::kStyle:
      console_message = "Applying inline style";
      break;
  }

  std::string suffix;
  if (source_list->allow_inline &&
      CSPSourceListIsHashOrNoncePresent(*source_list)) {
    // If inline is allowed, but a hash or nonce is present, we ignore
    // 'unsafe-inline'. Throw a reasonable error.
    suffix =
        " Note that 'unsafe-inline' is ignored if either a hash or nonce value "
        "is present in the source list.";
  } else {
    // The hash that would allow the content, which Blink works out in
    // CSPDirectiveListAllowInline() before it knows whether a refusal needs
    // it, and the Page only for one.
    std::string hash_value;
    switch (inline_type) {
      case InlineType::kNavigation:
      case InlineType::kScriptAttribute:
        hash_value = "sha256-...";
        break;

      case InlineType::kScript:
      case InlineType::kScriptSpeculationRules:
      case InlineType::kStyleAttribute:
      case InlineType::kStyle:
        hash_value = GetSha256String(source);
        break;
    }
    suffix = base::StrCat({" Either the 'unsafe-inline' keyword, a hash ('",
                           hash_value,
                           "'), or a nonce ('nonce-...') is required to enable "
                           "inline execution."});

    if (!CheckUnsafeHashesAllowed(inline_type, source_list)) {
      suffix = base::StrCat(
          {suffix,
           " Note that hashes do not apply to event handlers, style "
           "attributes and javascript: navigations unless the "
           "'unsafe-hashes' keyword is present."});
    }

    if (directive_type == CSPDirectiveName::kDefaultSrc) {
      suffix = base::StrCat(
          {suffix, " Note also that '", is_script ? "script" : "style",
           "-src' was not explicitly set, so 'default-src' is used as a "
           "fallback."});
    }
  }

  const std::string raw_directive =
      GetRawDirectiveForMessage(policy, directive_type);
  const std::string message = base::StrCat(
      {console_message,
       " violates the following Content Security Policy directive '",
       raw_directive, "'.", suffix});
  const std::u16string effective_directive = DirectiveName(effective_type);
  ReportViolation(
      policy,
      {.directive = effective_directive,
       .blocked_uri = u"inline",
       .console_message = message,
       .sample = source_list->report_sample ? source : std::u16string_view(),
       .element = element,
       .location = &location});

  return IsReportOnly(policy);
}

bool ContentSecurityPolicy::AllowBaseURI(const GURL& url) {
  // `base-uri` isn't affected by 'upgrade-insecure-requests', so we use
  // CheckHeaderType::kCheckAll to check both report-only and enforce headers
  // here.
  return AllowFromSource(
      CSPDirectiveName::kBaseURI, url, url, RedirectStatus::kNoRedirect,
      ReportingDisposition::kReport, CheckHeaderType::kCheckAll,
      std::u16string_view(),
      /*integrity_metadata=*/nullptr, ParserDisposition::kParserInserted);
}

// static
bool ContentSecurityPolicy::AllowBaseURI(
    const GURL& url,
    const std::vector<network::ContentSecurityPolicy>& policies) {
  for (const network::ContentSecurityPolicy& policy : policies) {
    if (!CSPDirectiveListAllowFromSource(policy, /*reporter=*/nullptr,
                                         CSPDirectiveName::kBaseURI, url, url)
             .IsAllowed()) {
      return false;
    }
  }
  return true;
}

// https://w3c.github.io/webappsec-csp/#does-request-violate-policy
bool ContentSecurityPolicy::AllowRequest(
    RequestContext request_context,
    const GURL& url,
    std::u16string_view nonce,
    const IntegrityMetadataSet& integrity_metadata,
    ParserDisposition parser_disposition,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting,
    CheckHeaderType check_header_type) {
  // A document or worker without policies asks nothing more.
  if (policies_.empty()) {
    return true;
  }
  // [spec] https://w3c.github.io/webappsec-csp/#does-request-violate-policy
  // 1. If request’s initiator is "prefetch", then return the result of
  // executing "Does resource hint request violate policy?" on request and
  // policy.
  if (request_context == RequestContext::kPrefetch) {
    return std::ranges::all_of(
        policies_, [&](const network::ContentSecurityPolicy& policy) {
          return !CheckHeaderTypeMatches(check_header_type, reporting,
                                         policy.header.type) ||
                 AllowResourceHintRequestForPolicy(
                     policy, url, nonce, integrity_metadata, parser_disposition,
                     url_before_redirects, redirect_status, reporting);
        });
  }

  const std::optional<CSPDirectiveName> type =
      GetDirectiveTypeFromRequestContextType(request_context);

  if (!type) {
    return true;
  }
  return AllowFromSource(*type, url, url_before_redirects, redirect_status,
                         reporting, check_header_type, nonce,
                         &integrity_metadata, parser_disposition);
}

bool ContentSecurityPolicy::AllowConnectToSource(
    const GURL& url,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting,
    CheckHeaderType check_header_type) {
  return AllowFromSource(
      CSPDirectiveName::kConnectSrc, url, url_before_redirects, redirect_status,
      reporting, check_header_type, std::u16string_view(),
      /*integrity_metadata=*/nullptr, ParserDisposition::kParserInserted);
}

bool ContentSecurityPolicy::AllowScriptFromSource(
    const GURL& url,
    std::u16string_view nonce,
    const IntegrityMetadataSet& integrity_metadata,
    ParserDisposition parser_disposition,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting,
    CheckHeaderType check_header_type) {
  return AllowFromSource(CSPDirectiveName::kScriptSrcElem, url,
                         url_before_redirects, redirect_status, reporting,
                         check_header_type, nonce, &integrity_metadata,
                         parser_disposition);
}

bool ContentSecurityPolicy::AllowWorkerContextFromSource(const GURL& url) {
  return AllowFromSource(
      CSPDirectiveName::kWorkerSrc, url, url, RedirectStatus::kNoRedirect,
      ReportingDisposition::kReport, CheckHeaderType::kCheckAll,
      std::u16string_view(),
      /*integrity_metadata=*/nullptr, ParserDisposition::kParserInserted);
}

bool ContentSecurityPolicy::AllowObjectFromSource(const GURL& url) {
  return AllowFromSource(
      CSPDirectiveName::kObjectSrc, url, url, RedirectStatus::kNoRedirect,
      ReportingDisposition::kReport, CheckHeaderType::kCheckAll,
      std::u16string_view(),
      /*integrity_metadata=*/nullptr, ParserDisposition::kParserInserted);
}

bool ContentSecurityPolicy::AllowFormAction(const GURL& url) {
  return AllowFromSource(
      CSPDirectiveName::kFormAction, url, url, RedirectStatus::kNoRedirect,
      ReportingDisposition::kReport, CheckHeaderType::kCheckAll,
      std::u16string_view(),
      /*integrity_metadata=*/nullptr, ParserDisposition::kParserInserted);
}

void ContentSecurityPolicy::ReportBrowserViolation(
    const network::CSPViolation& violation) {
  if (!delegate_) {
    return;
  }
  delegate_->AddConsoleMessage(ConsoleLevel::kError, violation.console_message);
  network::ContentSecurityPolicy policy;
  policy.header.header_value = violation.header;
  policy.header.type = violation.type;
  const std::u16string directive =
      base::UTF8ToUTF16(violation.effective_directive);
  // The effective directive's type, as far as StripURLForUseInReport() asks.
  CSPDirectiveName type = CSPDirectiveName::kUnknown;
  for (const CSPDirectiveName candidate :
       {CSPDirectiveName::kFrameSrc, CSPDirectiveName::kFencedFrameSrc,
        CSPDirectiveName::kObjectSrc}) {
    if (network::ToString(candidate) == violation.effective_directive) {
      type = candidate;
    }
  }
  const std::u16string blocked_uri = StripURLForUseInReport(
      delegate_->GetSecurityOrigin(), violation.blocked_url, type);
  Violation report;
  report.directive = directive;
  report.blocked_uri = blocked_uri;
  report.log_to_console = false;
  report.browser_location = &violation.source_location;
  ReportViolation(policy, report);
}

// static
network::SourceLocation ContentSecurityPolicy::CaptureSourceLocation(
    const Window& window) {
  network::SourceLocation location;
  bindings::SecurityPolicyViolationEventInit init;
  if (SetSourceLocation(init)) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope scope(isolate);
    const v8::Local<v8::StackTrace> trace =
        v8::StackTrace::CurrentStackTrace(isolate, 1, kSourceLocationOptions);
    const v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, 0);
    std::u16string script_url;
    const v8::Local<v8::String> name = frame->GetScriptNameOrSourceURL();
    if (!name.IsEmpty()) {
      script_url.resize(name->Length());
      name->WriteV2(isolate, 0, name->Length(),
                    reinterpret_cast<uint16_t*>(script_url.data()));
    }
    location.url = base::UTF16ToUTF8(script_url);
    location.line = static_cast<uint32_t>(std::max(frame->GetLineNumber(), 0));
    location.column = static_cast<uint32_t>(std::max(frame->GetColumn(), 0));
    return location;
  }
  if (const Document* const document = window.Document()) {
    if (const std::optional<MarkupPosition> position =
            document->ParsingLinePosition()) {
      location.url = base::UTF16ToUTF8(document->UrlForBinding());
      location.line = static_cast<uint32_t>(position->line + 1);
      location.column = static_cast<uint32_t>(position->column + 1);
    }
  }
  return location;
}

bool ContentSecurityPolicy::AllowImageFromSource(
    const GURL& url,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting,
    CheckHeaderType check_header_type) {
  return AllowFromSource(
      CSPDirectiveName::kImgSrc, url, url_before_redirects, redirect_status,
      reporting, check_header_type, std::u16string_view(),
      /*integrity_metadata=*/nullptr, ParserDisposition::kParserInserted);
}

bool ContentSecurityPolicy::AllowFromSource(
    CSPDirectiveName type,
    const GURL& url,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting,
    CheckHeaderType check_header_type,
    std::u16string_view nonce,
    const IntegrityMetadataSet* integrity_metadata,
    ParserDisposition parser_disposition) {
  // No scheme of a Page bypasses the policies, as an extension's may in
  // Chrome (ShouldBypassContentSecurityPolicy()).
  network::CSPCheckResult result = network::CSPCheckResult::Allowed();
  for (const network::ContentSecurityPolicy& policy : policies_) {
    if (!CheckHeaderTypeMatches(check_header_type, reporting,
                                policy.header.type)) {
      continue;
    }
    result &= CSPDirectiveListAllowFromSource(
        policy, this, type, url, url_before_redirects, redirect_status,
        reporting, nonce, integrity_metadata, parser_disposition);
  }
  return result.IsAllowed();
}

// [spec] https://w3c.github.io/webappsec-csp/#does-resource-hint-violate-policy
bool ContentSecurityPolicy::AllowResourceHintRequestForPolicy(
    const network::ContentSecurityPolicy& policy,
    const GURL& url,
    std::u16string_view nonce,
    const IntegrityMetadataSet& integrity_metadata,
    ParserDisposition parser_disposition,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting) {
  // The loop ignores default-src directives, which is the directive to report
  // for resource hints. So we don't need to check report-only policies.
  if (policy.header.type == network::ContentSecurityPolicyType::kEnforce) {
    for (CSPDirectiveName type : {
             CSPDirectiveName::kChildSrc,
             CSPDirectiveName::kConnectSrc,
             CSPDirectiveName::kFontSrc,
             CSPDirectiveName::kFrameSrc,
             CSPDirectiveName::kImgSrc,
             CSPDirectiveName::kManifestSrc,
             CSPDirectiveName::kMediaSrc,
             CSPDirectiveName::kObjectSrc,
             CSPDirectiveName::kScriptSrc,
             CSPDirectiveName::kScriptSrcV2,
             CSPDirectiveName::kScriptSrcElem,
             CSPDirectiveName::kStyleSrc,
             CSPDirectiveName::kStyleSrcElem,
             CSPDirectiveName::kWorkerSrc,
         }) {
      if (CSPDirectiveListAllowFromSource(
              policy, this, type, url, url_before_redirects, redirect_status,
              ReportingDisposition::kSuppressReporting, nonce,
              &integrity_metadata, parser_disposition)) {
        return true;
      }
    }
  }
  // Check default-src with the given reporting disposition, to allow reporting
  // if needed.
  return CSPDirectiveListAllowFromSource(
             policy, this, CSPDirectiveName::kDefaultSrc, url,
             url_before_redirects, redirect_status, reporting, nonce,
             &integrity_metadata, parser_disposition)
      .IsAllowed();
}

// static
network::CSPCheckResult ContentSecurityPolicy::CSPDirectiveListAllowFromSource(
    const network::ContentSecurityPolicy& policy,
    ContentSecurityPolicy* reporter,
    CSPDirectiveName type,
    const GURL& url,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting,
    std::u16string_view nonce,
    const IntegrityMetadataSet* integrity_metadata,
    ParserDisposition parser_disposition) {
  DCHECK(type == CSPDirectiveName::kBaseURI ||
         type == CSPDirectiveName::kConnectSrc ||
         type == CSPDirectiveName::kDefaultSrc ||
         type == CSPDirectiveName::kFontSrc ||
         type == CSPDirectiveName::kFormAction ||
         // FrameSrc and ChildSrc enabled here only for the resource hint check
         type == CSPDirectiveName::kChildSrc ||
         type == CSPDirectiveName::kFrameSrc ||
         type == CSPDirectiveName::kImgSrc ||
         type == CSPDirectiveName::kManifestSrc ||
         type == CSPDirectiveName::kMediaSrc ||
         type == CSPDirectiveName::kObjectSrc ||
         type == CSPDirectiveName::kScriptSrc ||
         type == CSPDirectiveName::kScriptSrcV2 ||
         type == CSPDirectiveName::kScriptSrcElem ||
         type == CSPDirectiveName::kStyleSrc ||
         type == CSPDirectiveName::kStyleSrcElem ||
         type == CSPDirectiveName::kWorkerSrc);

  if (type == CSPDirectiveName::kObjectSrc) {
    if (url.SchemeIs(url::kAboutScheme)) {
      return network::CSPCheckResult::Allowed();
    }
  }

  if (type == CSPDirectiveName::kWorkerSrc && AllowDynamicWorker(policy)) {
    return network::CSPCheckResult::Allowed();
  }

  const CSPOperativeDirective directive = OperativeDirective(policy, type);
  if (type == CSPDirectiveName::kScriptSrcElem ||
      type == CSPDirectiveName::kStyleSrcElem) {
    if (IsMatchingNoncePresent(directive.source_list, nonce)) {
      return network::CSPCheckResult::Allowed();
    }
  }

  if (type == CSPDirectiveName::kScriptSrcElem) {
    if (parser_disposition == ParserDisposition::kNotParserInserted &&
        CSPDirectiveListAllowDynamic(policy, type)) {
      return network::CSPCheckResult::Allowed();
    }
    if (integrity_metadata && AreAllMatchingIntegrityChecksPresent(
                                  directive.source_list, *integrity_metadata)) {
      return network::CSPCheckResult::Allowed();
    }
    // 'strict-dynamic-url' and the hash of a URL count only where
    // CSPHashesV1, an origin trial in Chrome 157, gives a document the
    // extended hashes of script-src.
  }

  return CheckSource(policy, reporter, directive.type, directive.source_list,
                     url, type, url_before_redirects, redirect_status,
                     reporting);
}

// static
network::CSPCheckResult ContentSecurityPolicy::CheckSource(
    const network::ContentSecurityPolicy& policy,
    ContentSecurityPolicy* reporter,
    CSPDirectiveName directive_type,
    const network::CSPSourceList* source_list,
    const GURL& url,
    CSPDirectiveName effective_type,
    const GURL& url_before_redirects,
    RedirectStatus redirect_status,
    ReportingDisposition reporting) {
  if (!source_list) {
    return network::CSPCheckResult::Allowed();
  }

  // If |url| is empty, fall back to the policy URL to ensure that
  // <object>'s without a `src` can be blocked/allowed, as they can
  // still load plugins even though they don't actually have a URL.
  // FallbackUrlForPlugin(): the URL of the document or worker, none without.
  const GURL url_to_check = url.is_empty() && reporter && reporter->delegate_
                                ? GURL(reporter->delegate_->Url())
                                : url;
  std::string suffix;
  // A URL that is not valid, as a base element's may be, has no scheme, host
  // or path as a KURL has none, and so matches no source.
  network::CSPCheckResult result =
      url_to_check.is_valid()
          ? CSPSourceListAllows(*source_list, policy.self_origin, url_to_check,
                                /*followed_redirect=*/redirect_status ==
                                    RedirectStatus::kFollowedRedirect)
          : network::CSPCheckResult::Blocked();

  if (result) {
    if (CheckDynamic(source_list, effective_type)) {
      // We ignore URL-based allowlists if we're allowing dynamic script
      // injection.
      suffix =
          " Note that 'strict-dynamic' is present, so host-based allowlisting "
          "is disabled.";
    } else if (!source_list->url_hashes.empty()) {
      // We ignore URL-based allowlists if there's a URL hash present.
      suffix =
          " Note that the directive contains a URL hash, so host-based "
          "allowlisting is disabled.";
    } else {
      return result;
    }
  }

  if (reporter && reporting == ReportingDisposition::kReport) {
    reporter->ReportViolationForCheckSource(policy, directive_type,
                                            *source_list, url, effective_type,
                                            url_before_redirects, suffix);
  }

  return network::CSPCheckResult(IsReportOnly(policy));
}

void ContentSecurityPolicy::ReportViolationForCheckSource(
    const network::ContentSecurityPolicy& policy,
    CSPDirectiveName directive_type,
    const network::CSPSourceList& source_list,
    const GURL& url,
    CSPDirectiveName effective_type,
    const GURL& url_before_redirects,
    std::string_view suffix) {
  std::string message_suffix(suffix);
  const std::string directive_name = network::ToString(directive_type);
  const std::string effective_directive_name =
      network::ToString(effective_type);
  if (directive_name != effective_directive_name) {
    message_suffix =
        base::StrCat({message_suffix, " Note that '", effective_directive_name,
                      "' was not explicitly set, so '", directive_name,
                      "' is used as a fallback."});
  }

  // Wildcards match network schemes ('http', 'https', 'ws', 'wss'), and the
  // scheme of the protected resource:
  // https://w3c.github.io/webappsec-csp/#match-url-to-source-expression.
  // Other schemes, including custom schemes, must be explicitly listed in a
  // source list.
  if (source_list.allow_star) {
    message_suffix = base::StrCat(
        {message_suffix,
         " Note that '*' matches only URLs with network schemes ('http', "
         "'https', 'ws', 'wss'), or URLs whose scheme matches `self`'s "
         "scheme. The scheme '",
         url.is_valid() ? url.scheme() : std::string_view(),
         ":' must be added explicitly."});
  }

  const std::string raw_directive =
      GetRawDirectiveForMessage(policy, directive_type);
  // The hash of the URL that Blink adds for a script or worker goes only to
  // reports, which a Page does not send.
  const std::string message = base::StrCat(
      {CheckSourcePrefix(effective_type), ElidedString(url),
       "' violates the following Content Security Policy directive: \"",
       raw_directive, "\".", message_suffix});
  // GatherSecurityPolicyViolationEventData() strips the URL before any
  // redirect, which it may show whole.
  const std::u16string blocked_uri =
      delegate_ ? StripURLForUseInReport(delegate_->GetSecurityOrigin(),
                                         url_before_redirects, effective_type)
                : StripURLForUseInReport(url_before_redirects);
  const std::u16string effective_directive = DirectiveName(effective_type);
  ReportViolation(policy, {.directive = effective_directive,
                           .blocked_uri = blocked_uri,
                           .console_message = message});
}

bool ContentSecurityPolicy::AllowEval(ReportingDisposition reporting,
                                      ExceptionStatus exception_status,
                                      std::u16string_view content) {
  // https://w3c.github.io/webappsec-csp/#can-compile-strings
  // 'trusted-types-eval' applies _only_ when Trusted Types is enforced, i.e.
  // when some enforcing policy requires Trusted Types for 'script'.
  const bool trusted_types_enforced = std::ranges::any_of(
      policies_, [](const network::ContentSecurityPolicy& policy) {
        return CSPDirectiveListRequiresTrustedTypes(policy) &&
               !IsReportOnly(policy);
      });
  bool is_allowed = true;
  for (const network::ContentSecurityPolicy& policy : policies_) {
    is_allowed &= CSPDirectiveListAllowEval(policy, reporting, exception_status,
                                            content, trusted_types_enforced);
  }
  return is_allowed;
}

// CSPDirectiveListAllowEval() and CheckEvalAndReportViolation(), as Chrome
// 157 has them with CSPHashesV1 off, which leaves eval hashes unmatched.
bool ContentSecurityPolicy::CSPDirectiveListAllowEval(
    const network::ContentSecurityPolicy& policy,
    ReportingDisposition reporting,
    ExceptionStatus exception_status,
    std::u16string_view content,
    bool trusted_types_enforced) {
  // https://w3c.github.io/webappsec-csp/#can-compile-strings: If Trusted Types
  // are enforced and this policy's source list contains 'trusted-types-eval',
  // this policy does not block (nor report) the evaluation.
  if (trusted_types_enforced && CheckTrustedTypesEval(policy)) {
    return true;
  }
  const CSPOperativeDirective directive =
      OperativeDirective(policy, CSPDirectiveName::kScriptSrc);
  if (reporting != ReportingDisposition::kReport) {
    return IsReportOnly(policy) || CheckAllowEval(directive.source_list);
  }
  if (CheckAllowEval(directive.source_list)) {
    return true;
  }
  std::string suffix;
  if (directive.type == CSPDirectiveName::kDefaultSrc) {
    suffix =
        " Note that 'script-src' was not explicitly set, so 'default-src' is "
        "used as a fallback.";
  }
  const std::string raw_directive =
      GetRawDirectiveForMessage(policy, directive.type);
  // The console message will only be printed inside ReportEvalViolation if the
  // directive is report only (because the main part of the message is redundant
  // with the text included in the exception thrown otherwise).
  // Print the suffix here if that's not the case.
  if (!suffix.empty() && !IsReportOnly(policy) && delegate_) {
    delegate_->AddConsoleMessage(ConsoleLevel::kError, suffix);
  }
  const std::string message = base::StrCat(
      {"Evaluating a string as JavaScript violates the following Content "
       "Security Policy directive because 'unsafe-eval' is not an allowed "
       "source of script: \"",
       raw_directive, "\".", suffix, "\n"});
  ReportViolation(
      policy, {.directive = u"script-src",
               .blocked_uri = u"eval",
               .console_message = message,
               .log_to_console =
                   IsReportOnly(policy) ||
                   exception_status == ExceptionStatus::kWillNotThrowException,
               .sample = directive.source_list->report_sample
                             ? content.substr(0, kMaxSampleLength)
                             : std::u16string_view()});
  return IsReportOnly(policy);
}

bool ContentSecurityPolicy::AllowWasmCodeGeneration(
    ReportingDisposition reporting,
    ExceptionStatus exception_status,
    std::u16string_view content) {
  bool is_allowed = true;
  for (const network::ContentSecurityPolicy& policy : policies_) {
    is_allowed &= CSPDirectiveListAllowWasmCodeGeneration(
        policy, reporting, exception_status, content);
  }
  return is_allowed;
}

// CSPDirectiveListAllowWasmCodeGeneration() and
// CheckWasmEvalAndReportViolation(), where a page's scheme has no
// 'wasm-eval'.
bool ContentSecurityPolicy::CSPDirectiveListAllowWasmCodeGeneration(
    const network::ContentSecurityPolicy& policy,
    ReportingDisposition reporting,
    ExceptionStatus exception_status,
    std::u16string_view content) {
  if (reporting != ReportingDisposition::kReport) {
    return IsReportOnly(policy) || CheckWasmEval(policy);
  }
  if (CheckWasmEval(policy)) {
    return true;
  }
  const CSPOperativeDirective directive =
      OperativeDirective(policy, CSPDirectiveName::kScriptSrc);
  std::string suffix;
  if (directive.type == CSPDirectiveName::kDefaultSrc) {
    suffix =
        " Note that 'script-src' was not explicitly set, so 'default-src' is "
        "used as a fallback.";
  }
  const std::string raw_directive =
      GetRawDirectiveForMessage(policy, directive.type);
  const std::string message = base::StrCat(
      {"Compiling or instantiating a WebAssembly module violates the following "
       "Content Security policy directive because 'unsafe-eval' is not an "
       "allowed source of script: \"",
       raw_directive, "\".", suffix});
  ReportViolation(
      policy,
      {.directive = u"script-src",
       .blocked_uri = u"wasm-eval",
       .console_message = message,
       .log_to_console =
           IsReportOnly(policy) ||
           exception_status == ExceptionStatus::kWillNotThrowException,
       .sample = directive.source_list->report_sample ? content
                                                      : std::u16string_view()});
  return IsReportOnly(policy);
}

void ContentSecurityPolicy::ComputeInternalStateForParsedPolicy(
    const network::ContentSecurityPolicy& policy) {
  if (policy.header.source == network::ContentSecurityPolicySource::kHTTP) {
    header_delivered_ = true;
  }
  // EnforceStrictMixedContentChecking() and UpgradeInsecureRequests(); the
  // parser keeps upgrade-insecure-requests of no report-only policy.
  if (policy.block_all_mixed_content && !IsReportOnly(policy)) {
    insecure_request_policy_ |= kBlockAllMixedContent;
  }
  if (policy.upgrade_insecure_requests) {
    insecure_request_policy_ |= kUpgradeInsecureRequests;
  }
  // CSPDirectiveListRequiresTrustedTypes(): enforcing or not.
  if (policy.require_trusted_types_for ==
      network::CSPRequireTrustedTypesFor::kScript) {
    require_trusted_types_ = true;
  }
  // ShouldCheckEval()'s loop over the policies, kept as each comes.
  should_check_eval_ |= CSPDirectiveListShouldCheckEval(policy);
  // The first policy's messages, as Blink keeps them.
  std::u16string disable_eval_message;
  if (CSPDirectiveListShouldDisableEval(policy, disable_eval_message) &&
      !disable_eval_error_message_) {
    disable_eval_error_message_ = std::move(disable_eval_message);
  }
  std::u16string disable_wasm_eval_message;
  if (CSPDirectiveListShouldDisableWasmEval(policy,
                                            disable_wasm_eval_message) &&
      !disable_wasm_eval_error_message_) {
    disable_wasm_eval_error_message_ = std::move(disable_wasm_eval_message);
  }
  // Since hashes are per-directive, but inline content is checked against
  // every directive that could apply, the algorithms of the script and style
  // directives' hashes are the ones that matter.
  for (const auto& [name, source_list] : policy.directives) {
    switch (name) {
      case CSPDirectiveName::kDefaultSrc:
      case CSPDirectiveName::kScriptSrc:
      case CSPDirectiveName::kScriptSrcAttr:
      case CSPDirectiveName::kScriptSrcElem:
      case CSPDirectiveName::kScriptSrcV2:
      case CSPDirectiveName::kStyleSrc:
      case CSPDirectiveName::kStyleSrcAttr:
      case CSPDirectiveName::kStyleSrcElem:
        for (const network::IntegrityMetadata& hash : source_list.hashes) {
          hash_algorithms_used_.insert(hash.algorithm);
        }
        for (const network::IntegrityMetadata& hash : source_list.eval_hashes) {
          hash_algorithms_used_.insert(hash.algorithm);
        }
        break;
      default:
        break;
    }
  }
}

}  // namespace mitto
