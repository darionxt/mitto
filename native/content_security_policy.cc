// Copyright 2019 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.cc
// Upstream: services/network/public/cpp/content_security_policy/csp_context.cc

#include "mitto/content_security_policy.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include "base/base64url.h"
#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "mitto/csp_source.h"
#include "mitto/csp_source_list.h"
#include "mitto/is_potentially_trustworthy.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace mitto::network {

namespace {

using DirectivesMap =
    std::vector<std::pair<std::string_view, std::string_view>>;

// The required ASCII whitespace of CSP, the WHATWG Infra standard's: TAB, LF,
// FF, CR and SPACE, but not base::kWhitespaceASCII's VT.
constexpr std::string_view kCspWhitespace =
    base::as_string_view(base::kInfraAsciiWhitespace);

// Like base::SplitStringPiece(), but trimming kCspWhitespace.
std::vector<std::string_view> SplitAndTrim(std::string_view input,
                                           std::string_view delimiter) {
  std::vector<std::string_view> result;
  for (std::string_view piece :
       base::SplitStringPiece(input, delimiter, base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    piece = base::TrimString(piece, kCspWhitespace, base::TRIM_ALL);
    if (!piece.empty()) {
      result.push_back(piece);
    }
  }
  return result;
}

bool IsDirectiveNameCharacter(char c) {
  return base::IsAsciiAlphaNumeric(c) || c == '-';
}

bool IsDirectiveValueCharacter(char c) {
  // Whitespace and VCHAR, but not ',' and ';'.
  return std::ranges::contains(kCspWhitespace, c) ||
         (base::IsAsciiPrintable(c) && c != ',' && c != ';');
}

std::string ElideURLForReportViolation(const GURL& url) {
  return url.spec();
}

// script-src-v2 is not among the names: Chrome 157 has CSPScriptSrcV2 off.
CSPDirectiveName ToCSPDirectiveName(std::string_view name) {
  static constexpr std::pair<std::string_view, CSPDirectiveName> kNames[] = {
      {"base-uri", CSPDirectiveName::kBaseURI},
      {"block-all-mixed-content", CSPDirectiveName::kBlockAllMixedContent},
      {"child-src", CSPDirectiveName::kChildSrc},
      {"connect-src", CSPDirectiveName::kConnectSrc},
      {"default-src", CSPDirectiveName::kDefaultSrc},
      {"fenced-frame-src", CSPDirectiveName::kFencedFrameSrc},
      {"frame-ancestors", CSPDirectiveName::kFrameAncestors},
      {"frame-src", CSPDirectiveName::kFrameSrc},
      {"font-src", CSPDirectiveName::kFontSrc},
      {"form-action", CSPDirectiveName::kFormAction},
      {"img-src", CSPDirectiveName::kImgSrc},
      {"manifest-src", CSPDirectiveName::kManifestSrc},
      {"media-src", CSPDirectiveName::kMediaSrc},
      {"object-src", CSPDirectiveName::kObjectSrc},
      {"report-uri", CSPDirectiveName::kReportURI},
      {"require-trusted-types-for", CSPDirectiveName::kRequireTrustedTypesFor},
      {"sandbox", CSPDirectiveName::kSandbox},
      {"script-src", CSPDirectiveName::kScriptSrc},
      {"script-src-attr", CSPDirectiveName::kScriptSrcAttr},
      {"script-src-elem", CSPDirectiveName::kScriptSrcElem},
      {"style-src", CSPDirectiveName::kStyleSrc},
      {"style-src-attr", CSPDirectiveName::kStyleSrcAttr},
      {"style-src-elem", CSPDirectiveName::kStyleSrcElem},
      {"treat-as-public-address", CSPDirectiveName::kTreatAsPublicAddress},
      {"trusted-types", CSPDirectiveName::kTrustedTypes},
      {"upgrade-insecure-requests", CSPDirectiveName::kUpgradeInsecureRequests},
      {"worker-src", CSPDirectiveName::kWorkerSrc},
      {"report-to", CSPDirectiveName::kReportTo},
  };
  for (const auto& [known, directive] : kNames) {
    if (base::EqualsCaseInsensitiveASCII(name, known)) {
      return directive;
    }
  }
  return CSPDirectiveName::kUnknown;
}

bool SupportedInReportOnly(CSPDirectiveName directive) {
  switch (directive) {
    case CSPDirectiveName::kSandbox:
    case CSPDirectiveName::kUpgradeInsecureRequests:
    case CSPDirectiveName::kTreatAsPublicAddress:
      return false;

    case CSPDirectiveName::kBaseURI:
    case CSPDirectiveName::kBlockAllMixedContent:
    case CSPDirectiveName::kChildSrc:
    case CSPDirectiveName::kConnectSrc:
    case CSPDirectiveName::kDefaultSrc:
    case CSPDirectiveName::kFencedFrameSrc:
    case CSPDirectiveName::kFontSrc:
    case CSPDirectiveName::kFormAction:
    case CSPDirectiveName::kFrameAncestors:
    case CSPDirectiveName::kFrameSrc:
    case CSPDirectiveName::kImgSrc:
    case CSPDirectiveName::kManifestSrc:
    case CSPDirectiveName::kMediaSrc:
    case CSPDirectiveName::kObjectSrc:
    case CSPDirectiveName::kReportTo:
    case CSPDirectiveName::kReportURI:
    case CSPDirectiveName::kRequireTrustedTypesFor:
    case CSPDirectiveName::kScriptSrc:
    case CSPDirectiveName::kScriptSrcV2:
    case CSPDirectiveName::kScriptSrcAttr:
    case CSPDirectiveName::kScriptSrcElem:
    case CSPDirectiveName::kStyleSrc:
    case CSPDirectiveName::kStyleSrcAttr:
    case CSPDirectiveName::kStyleSrcElem:
    case CSPDirectiveName::kTrustedTypes:
    case CSPDirectiveName::kUnknown:
    case CSPDirectiveName::kWorkerSrc:
      return true;
  }
  NOTREACHED();
}

bool SupportedInMeta(CSPDirectiveName directive) {
  switch (directive) {
    case CSPDirectiveName::kFrameAncestors:
    case CSPDirectiveName::kReportURI:
    case CSPDirectiveName::kSandbox:
    case CSPDirectiveName::kTreatAsPublicAddress:
      return false;

    case CSPDirectiveName::kBaseURI:
    case CSPDirectiveName::kBlockAllMixedContent:
    case CSPDirectiveName::kChildSrc:
    case CSPDirectiveName::kConnectSrc:
    case CSPDirectiveName::kDefaultSrc:
    case CSPDirectiveName::kFencedFrameSrc:
    case CSPDirectiveName::kFontSrc:
    case CSPDirectiveName::kFormAction:
    case CSPDirectiveName::kFrameSrc:
    case CSPDirectiveName::kImgSrc:
    case CSPDirectiveName::kManifestSrc:
    case CSPDirectiveName::kMediaSrc:
    case CSPDirectiveName::kObjectSrc:
    case CSPDirectiveName::kReportTo:
    case CSPDirectiveName::kRequireTrustedTypesFor:
    case CSPDirectiveName::kScriptSrc:
    case CSPDirectiveName::kScriptSrcV2:
    case CSPDirectiveName::kScriptSrcAttr:
    case CSPDirectiveName::kScriptSrcElem:
    case CSPDirectiveName::kStyleSrc:
    case CSPDirectiveName::kStyleSrcAttr:
    case CSPDirectiveName::kStyleSrcElem:
    case CSPDirectiveName::kTrustedTypes:
    case CSPDirectiveName::kUnknown:
    case CSPDirectiveName::kUpgradeInsecureRequests:
    case CSPDirectiveName::kWorkerSrc:
      return true;
  }
  NOTREACHED();
}

// The message of a violation of `directive`, with $1 for the blocked URL and
// $2 for the policy that blocks it.
std::string ErrorMessage(CSPDirectiveName directive,
                         ContentSecurityPolicyType type) {
  std::string_view action;
  switch (directive) {
    case CSPDirectiveName::kFencedFrameSrc:
      action = "Framing '$1' as a fenced frame";
      break;
    case CSPDirectiveName::kFormAction:
      action = "Sending form data to '$1'";
      break;
    case CSPDirectiveName::kFrameAncestors:
    case CSPDirectiveName::kFrameSrc:
      action = "Framing '$1'";
      break;
    case CSPDirectiveName::kConnectSrc:
      action = "Connecting to '$1'";
      break;

    case CSPDirectiveName::kBaseURI:
    case CSPDirectiveName::kBlockAllMixedContent:
    case CSPDirectiveName::kChildSrc:
    case CSPDirectiveName::kDefaultSrc:
    case CSPDirectiveName::kFontSrc:
    case CSPDirectiveName::kImgSrc:
    case CSPDirectiveName::kManifestSrc:
    case CSPDirectiveName::kMediaSrc:
    case CSPDirectiveName::kObjectSrc:
    case CSPDirectiveName::kReportTo:
    case CSPDirectiveName::kReportURI:
    case CSPDirectiveName::kRequireTrustedTypesFor:
    case CSPDirectiveName::kSandbox:
    case CSPDirectiveName::kScriptSrc:
    case CSPDirectiveName::kScriptSrcV2:
    case CSPDirectiveName::kScriptSrcAttr:
    case CSPDirectiveName::kScriptSrcElem:
    case CSPDirectiveName::kStyleSrc:
    case CSPDirectiveName::kStyleSrcAttr:
    case CSPDirectiveName::kStyleSrcElem:
    case CSPDirectiveName::kTreatAsPublicAddress:
    case CSPDirectiveName::kTrustedTypes:
    case CSPDirectiveName::kUpgradeInsecureRequests:
    case CSPDirectiveName::kWorkerSrc:
    case CSPDirectiveName::kUnknown:
      NOTREACHED();
  }

  const bool report = type == ContentSecurityPolicyType::kReport;
  return base::StrCat(
      {action, " violates the following ", report ? "report-only " : "",
       "Content Security Policy directive: \"$2\". ",
       report ? "The violation has been logged, but no further action has "
                "been taken."
              : "The request has been blocked."});
}

void ReportViolation(CSPContext* context,
                     const ContentSecurityPolicy& policy,
                     const CSPDirectiveName effective_directive_name,
                     const CSPDirectiveName directive_name,
                     const GURL& url,
                     const SourceLocation& source_location) {
  // Some URLs must not be disclosed, nor where the script was, between
  // documents of different origins.
  GURL blocked_url = directive_name == CSPDirectiveName::kFrameAncestors
                         ? GURL(ToString(policy.self_origin))
                         : url;
  const std::string blocked_url_scheme = blocked_url.GetScheme();
  SourceLocation safe_source_location = source_location;

  context->SanitizeDataForUseInCspViolation(directive_name, &blocked_url,
                                            &safe_source_location);

  const CSPSourceList& source_list =
      policy.directives.at(effective_directive_name);
  std::string message = base::ReplaceStringPlaceholders(
      ErrorMessage(directive_name, policy.header.type),
      {ElideURLForReportViolation(blocked_url),
       base::StrCat(
           {ToString(effective_directive_name), " ", ToString(source_list)})},
      nullptr);

  if (effective_directive_name != directive_name) {
    base::StrAppend(&message, {" Note that '", ToString(directive_name),
                               "' was not explicitly set, so '",
                               ToString(effective_directive_name),
                               "' is used as a fallback."});
  }

  // * matches the network schemes, http, https, ws and wss, and the scheme of
  // the protected resource. Others have to be listed.
  if (source_list.allow_star) {
    base::StrAppend(
        &message,
        {" Note that '*' matches only URLs with network schemes ('http', "
         "'https', 'ws', 'wss'), or URLs whose scheme matches `self`'s "
         "scheme. The scheme '",
         blocked_url_scheme, ":' must be added explicitly."});
  }

  message += "\n";

  CSPViolation violation;
  violation.directive = ToString(effective_directive_name);
  violation.effective_directive = ToString(directive_name);
  violation.console_message = std::move(message);
  violation.blocked_url = std::move(blocked_url);
  violation.report_endpoints = policy.report_endpoints;
  violation.use_reporting_api = policy.use_reporting_api;
  violation.header = policy.header.header_value;
  violation.type = policy.header.type;
  violation.source_location = std::move(safe_source_location);
  context->ReportContentSecurityPolicyViolation(std::move(violation));
}

GURL ExtractInnerURL(const GURL& url) {
  if (const GURL* inner_url = url.inner_url()) {
    return *inner_url;
  }
  return GURL(url.GetPath());
}

std::string InnermostScheme(const GURL& url) {
  if (url.SchemeIsFileSystem() || url.SchemeIsBlob()) {
    return ExtractInnerURL(url).GetScheme();
  }
  return url.GetScheme();
}

// Content of the schemes that bypass CSP is not held to the document's
// policies, but for frame-ancestors, which is about being embedded.
bool ShouldBypassContentSecurityPolicy(CSPContext* context,
                                       CSPDirectiveName directive,
                                       const GURL& url) {
  if (directive == CSPDirectiveName::kFrameAncestors) {
    return false;
  }
  return context->SchemeShouldBypassCSP(InnermostScheme(url));
}

// The directives of a policy's serialization, in order.
DirectivesMap ParseHeaderValue(std::string_view header) {
  DirectivesMap result;
  // Each token between semicolons, without the whitespace around it, unless
  // it is empty.
  for (std::string_view directive : SplitAndTrim(header, ";")) {
    // The name is what comes before whitespace, and the value what follows,
    // without the whitespace around it.
    const size_t pos = directive.find_first_of(kCspWhitespace);
    const std::string_view name = directive.substr(0, pos);
    std::string_view value;
    if (pos != std::string_view::npos) {
      value = base::TrimString(directive.substr(pos + 1), kCspWhitespace,
                               base::TRIM_ALL);
    }
    result.emplace_back(name, value);
  }
  return result;
}

// https://www.w3.org/TR/CSP3/#grammardef-scheme-part
bool ParseScheme(std::string_view scheme, CSPSource* csp_source) {
  if (scheme.empty() || !base::IsAsciiAlpha(scheme[0])) {
    return false;
  }
  const auto is_scheme_character = [](char c) {
    return base::IsAsciiAlpha(c) || base::IsAsciiDigit(c) || c == '+' ||
           c == '-' || c == '.';
  };
  if (!std::all_of(scheme.begin() + 1, scheme.end(), is_scheme_character)) {
    return false;
  }
  csp_source->scheme = base::ToLowerASCII(scheme);
  return true;
}

// https://www.w3.org/TR/CSP3/#grammardef-host-part
bool ParseHost(std::string_view host, CSPSource* csp_source) {
  if (host.empty()) {
    return false;
  }
  // * or *.
  if (host[0] == '*') {
    if (host.size() == 1) {
      csp_source->is_host_wildcard = true;
      return true;
    }
    if (host[1] != '.') {
      return false;
    }
    csp_source->is_host_wildcard = true;
    host = host.substr(2);
  }
  if (host.empty()) {
    return false;
  }
  const std::vector<std::string_view> host_pieces = base::SplitStringPiece(
      host, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  for (size_t i = 0; i < host_pieces.size(); ++i) {
    const std::string_view piece = host_pieces[i];
    // Only a trailing dot is allowed.
    if ((piece.empty() && i + 1 < host_pieces.size()) ||
        !std::ranges::all_of(piece, [](char c) {
          return base::IsAsciiAlpha(c) || base::IsAsciiDigit(c) || c == '-';
        })) {
      return false;
    }
  }
  csp_source->host = base::ToLowerASCII(host);
  return true;
}

// https://www.w3.org/TR/CSP3/#grammardef-port-part
bool ParsePort(std::string_view port, CSPSource* csp_source) {
  if (port.empty()) {
    return false;
  }
  if (port == "*") {
    csp_source->is_port_wildcard = true;
    return true;
  }
  if (!std::ranges::all_of(port, base::IsAsciiDigit<char>)) {
    return false;
  }
  return base::StringToInt(port, &csp_source->port);
}

// https://www.w3.org/TR/CSP3/#grammardef-path-part
bool ParsePath(std::string_view path, CSPSource* csp_source) {
  DCHECK(!path.empty());
  if (path[0] != '/') {
    return false;
  }
  csp_source->path = url::DecodeUrlEscapeSequences(
      path, url::DecodeUrlMode::kUtf8OrIsomorphic);
  return true;
}

bool IsBase64Char(char c) {
  return base::IsAsciiAlpha(c) || base::IsAsciiDigit(c) || c == '+' ||
         c == '-' || c == '_' || c == '/';
}

// Whether `expression` is base64: at least one character of it, and at most
// two '=' after them.
bool IsBase64(std::string_view expression) {
  const auto end = std::ranges::find_if_not(expression, IsBase64Char);
  const size_t count_1 = static_cast<size_t>(end - expression.begin());
  const std::string_view rest = expression.substr(count_1);
  const size_t count_2 = rest.find_first_not_of('=');
  return count_1 >= 1 && count_2 == std::string_view::npos && rest.size() <= 2;
}

// Parses a nonce-source, 'nonce-...'.
bool ParseNonce(std::string_view expression, std::string* nonce) {
  if (!base::StartsWith(expression, "'nonce-",
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return false;
  }
  const std::string_view subexpression =
      expression.substr(7, expression.length() - 8);
  if (!IsBase64(subexpression)) {
    return false;
  }
  if (expression.back() != '\'') {
    return false;
  }
  *nonce = std::string(subexpression);
  return true;
}

// Parses a hash-source without its quotes.
bool ParseUnquotedHash(std::string_view expression, IntegrityMetadata* hash) {
  static constexpr std::pair<std::string_view, IntegrityAlgorithm>
      kSupportedPrefixes[] = {
          {"sha256-", IntegrityAlgorithm::kSha256},
          {"sha384-", IntegrityAlgorithm::kSha384},
          {"sha512-", IntegrityAlgorithm::kSha512},
          {"sha-256-", IntegrityAlgorithm::kSha256},
          {"sha-384-", IntegrityAlgorithm::kSha384},
          {"sha-512-", IntegrityAlgorithm::kSha512},
          {"ed25519-", IntegrityAlgorithm::kEd25519},
      };
  for (const auto& [prefix, type] : kSupportedPrefixes) {
    if (!base::StartsWith(expression, prefix,
                          base::CompareCase::INSENSITIVE_ASCII)) {
      continue;
    }
    const std::string_view subexpression = expression.substr(prefix.size());
    if (!IsBase64(subexpression)) {
      return false;
    }
    hash->algorithm = type;
    // Both base64url and base64 are taken.
    std::string normalized_value;
    base::ReplaceChars(subexpression, "+", "-", &normalized_value);
    base::ReplaceChars(normalized_value, "/", "_", &normalized_value);
    std::string out;
    if (!base::Base64UrlDecode(normalized_value,
                               base::Base64UrlDecodePolicy::IGNORE_PADDING,
                               &out)) {
      return false;
    }
    hash->value = std::vector<uint8_t>(out.begin(), out.end());
    return true;
  }
  return false;
}

bool ParseHash(std::string_view expression, IntegrityMetadata* hash) {
  if (expression.size() < 2 || expression.front() != '\'' ||
      expression.back() != '\'') {
    return false;
  }
  return ParseUnquotedHash(expression.substr(1, expression.length() - 2), hash);
}

IntegrityAlgorithm StrongestHashAlgorithm(
    std::optional<IntegrityAlgorithm> previous,
    IntegrityAlgorithm current) {
  return previous ? std::max(*previous, current) : current;
}

bool ParsePrefixedHash(std::string_view prefix,
                       std::string_view expression,
                       IntegrityMetadata* hash) {
  if (!base::StartsWith(expression, prefix,
                        base::CompareCase::INSENSITIVE_ASCII) ||
      expression.back() != '\'') {
    return false;
  }
  return ParseUnquotedHash(
      expression.substr(prefix.length(),
                        expression.length() - prefix.length() - 1),
      hash);
}

bool ParseURLHash(std::string_view expression, IntegrityMetadata* hash) {
  return ParsePrefixedHash("'url-", expression, hash);
}

bool ParseEvalHash(std::string_view expression, IntegrityMetadata* hash) {
  return ParsePrefixedHash("'eval-", expression, hash);
}

// https://w3c.github.io/trusted-types/dist/spec/#require-trusted-types-for-csp-directive
CSPRequireTrustedTypesFor ParseRequireTrustedTypesFor(
    std::string_view value,
    std::vector<std::string>& parsing_errors) {
  CSPRequireTrustedTypesFor out = CSPRequireTrustedTypesFor::kNone;
  for (const std::string_view expression :
       base::SplitStringPiece(value, kCspWhitespace, base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    if (expression == "'script'") {
      out = CSPRequireTrustedTypesFor::kScript;
      continue;
    }
    std::string_view hint;
    if (expression == "script" || expression == "scripts" ||
        expression == "'scripts'") {
      hint = " Did you mean 'script'?";
    }
    parsing_errors.push_back(
        base::StrCat({"Invalid expression in 'require-trusted-types-for' "
                      "Content Security Policy directive: ",
                      expression, ".", hint, "\n"}));
  }
  if (out == CSPRequireTrustedTypesFor::kNone) {
    parsing_errors.emplace_back(
        "'require-trusted-types-for' Content Security Policy directive is "
        "empty; The directive has no effect.\n");
  }
  return out;
}

// tt-policy-name.
bool IsValidTrustedTypesPolicyName(std::string_view value) {
  return std::ranges::all_of(value, [](char c) {
    return base::IsAsciiAlpha(c) || base::IsAsciiDigit(c) ||
           std::string_view("-#=_/@.%").find(c) != std::string_view::npos;
  });
}

// https://w3c.github.io/trusted-types/dist/spec/#trusted-types-csp-directive
CSPTrustedTypes ParseTrustedTypes(std::string_view value,
                                  std::vector<std::string>& parsing_errors) {
  CSPTrustedTypes out;
  const std::vector<std::string_view> pieces = base::SplitStringPiece(
      value, kCspWhitespace, base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (pieces.size() == 1 && pieces[0] == "'none'") {
    return out;
  }
  for (const std::string_view expression : pieces) {
    if (expression == "*") {
      out.allow_any = true;
    } else if (base::EqualsCaseInsensitiveASCII(expression,
                                                "'allow-duplicates'")) {
      out.allow_duplicates = true;
    } else if (base::EqualsCaseInsensitiveASCII(expression, "'none'")) {
      parsing_errors.emplace_back(
          "The value of the Content Security Policy directive "
          "'trusted_types' contains an invalid policy: 'none'. It will be "
          "ignored. Note that 'none' has no effect unless it is the only "
          "expression in the directive value.");
    } else if (IsValidTrustedTypesPolicyName(expression)) {
      out.list.emplace_back(expression);
    } else {
      parsing_errors.push_back(
          base::StrCat({"The value of the Content Security Policy directive "
                        "'trusted_types' contains an invalid policy: '",
                        expression, "'. It will be ignored."}));
    }
  }
  return out;
}

// Parses report-uri or report-to.
// https://w3c.github.io/webappsec-csp/#directives-reporting
void ParseReportDirective(const GURL& request_url,
                          std::string_view value,
                          bool using_reporting_api,
                          std::vector<std::string>* report_endpoints,
                          std::vector<std::string>& parsing_errors) {
  const std::vector<std::string_view> values = base::SplitStringPiece(
      value, kCspWhitespace, base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (using_reporting_api && values.size() > 1) {
    parsing_errors.emplace_back(
        "The Content Security Policy directive 'report-to' contains more than "
        "one endpoint. Only the first one will be used, the other ones will be "
        "ignored.");
  }
  for (const std::string_view uri : values) {
    // report-to names an endpoint of the Report-To header, only one; each
    // URL of report-uri resolves against the URL of the response.
    if (using_reporting_api) {
      report_endpoints->emplace_back(uri);
      break;
    }
    const GURL url = request_url.Resolve(uri);
    if (request_url.SchemeIs(url::kHttpsScheme) &&
        !IsUrlPotentiallyTrustworthy(url)) {
      parsing_errors.push_back(base::StrCat(
          {"The Content Security Policy directive 'report-uri' specifies as "
           "endpoint '",
           uri,
           "'. This endpoint will be ignored since it violates the policy for "
           "Mixed Content."}));
      continue;
    }
    if (!url.is_valid()) {
      parsing_errors.push_back(base::StrCat(
          {"The Content Security Policy directive 'report-uri' specifies an "
           "invalid endpoint '",
           uri, "'. It will be ignored."}));
      continue;
    }
    report_endpoints->push_back(url.spec());
  }
}

void WarnIfDirectiveValueNotEmpty(
    const std::pair<std::string_view, std::string_view>& directive,
    std::vector<std::string>& parsing_errors) {
  if (!directive.second.empty()) {
    parsing_errors.push_back(base::StrCat(
        {"The Content Security Policy directive '", directive.first,
         "' should be empty, but was delivered with a value of '",
         directive.second,
         "'. The directive has been applied, and the value ignored."}));
  }
}

CSPSource ComputeSelfOrigin(const GURL& url) {
  if (url.GetScheme() == url::kFileScheme) {
    // A file: URL's host is localhost or nothing, as the platform has it, so
    // 'self' forgets it.
    return CSPSource(url::kFileScheme, "", url::PORT_UNSPECIFIED, "", false,
                     false);
  }
  return CSPSource(url.GetScheme(), url.GetHost(), url.EffectiveIntPort(), "",
                   false, false);
}

std::string UnrecognizedDirectiveErrorMessage(std::string_view directive_name) {
  if (base::EqualsCaseInsensitiveASCII(directive_name, "allow")) {
    return "The 'allow' directive has been replaced with 'default-src'. Please "
           "use that directive instead, as 'allow' has no effect.";
  }
  if (base::EqualsCaseInsensitiveASCII(directive_name, "options")) {
    return "The 'options' directive has been replaced with the 'unsafe-inline' "
           "and 'unsafe-eval' source expressions for the 'script-src' and "
           "'style-src' directives. Please use those directives instead, as "
           "'options' has no effect.";
  }
  if (base::EqualsCaseInsensitiveASCII(directive_name, "policy-uri")) {
    return "The 'policy-uri' directive has been removed from the "
           "specification. Please specify a complete policy via the "
           "Content-Security-Policy header.";
  }
  if (base::EqualsCaseInsensitiveASCII(directive_name, "plugin-types")) {
    return "The Content-Security-Policy directive 'plugin-types' has been "
           "removed from the specification. If you want to block plugins, "
           "consider specifying \"object-src 'none'\" instead.";
  }
  return base::StrCat({"Unrecognized Content-Security-Policy directive '",
                       directive_name, "'."});
}

void AddContentSecurityPolicyFromHeader(std::string_view header,
                                        ContentSecurityPolicyType type,
                                        ContentSecurityPolicySource source,
                                        const GURL& base_url,
                                        ContentSecurityPolicy& out) {
  const DirectivesMap directives = ParseHeaderValue(header);
  out.header = ContentSecurityPolicyHeader(std::string(header), type, source);
  out.self_origin = ComputeSelfOrigin(base_url);

  for (const auto& directive : directives) {
    if (!std::ranges::all_of(directive.first, IsDirectiveNameCharacter)) {
      out.parsing_errors.push_back(base::StrCat(
          {"The Content-Security-Policy directive name '", directive.first,
           "' contains one or more invalid characters. Only ASCII "
           "alphanumeric characters or dashes '-' are allowed in directive "
           "names."}));
      continue;
    }

    const CSPDirectiveName directive_name = ToCSPDirectiveName(directive.first);
    if (directive_name == CSPDirectiveName::kUnknown) {
      out.parsing_errors.push_back(
          UnrecognizedDirectiveErrorMessage(directive.first));
      continue;
    }

    // A directive of a name already parsed is skipped.
    // https://www.w3.org/TR/CSP3/#parse-serialized-policy
    if (out.raw_directives.contains(directive_name)) {
      out.parsing_errors.push_back(base::StrCat(
          {"Ignoring duplicate Content-Security-Policy directive '",
           directive.first, "'."}));
      continue;
    }
    out.raw_directives[directive_name] = std::string(directive.second);

    if (!std::ranges::all_of(directive.second, IsDirectiveValueCharacter)) {
      out.parsing_errors.push_back(base::StrCat(
          {"The value for the Content-Security-Policy directive '",
           directive.first,
           "' contains one or more invalid characters. In a source "
           "expression, non-whitespace characters outside ASCII 0x21-0x7E "
           "must be Punycode-encoded, as described in RFC 3492 "
           "(https://tools.ietf.org/html/rfc3492), if part of the hostname "
           "and percent-encoded, as described in RFC 3986, section 2.1 "
           "(http://tools.ietf.org/html/rfc3986#section-2.1), if part of the "
           "path."}));
      continue;
    }

    if (type == ContentSecurityPolicyType::kReport &&
        !SupportedInReportOnly(directive_name)) {
      out.parsing_errors.push_back(base::StrCat(
          {"The Content Security Policy directive '", directive.first,
           "' is ignored when delivered in a report-only "
           "policy."}));
      continue;
    }

    if (source == ContentSecurityPolicySource::kMeta &&
        !SupportedInMeta(directive_name)) {
      out.parsing_errors.push_back(base::StrCat(
          {"The Content Security Policy directive '", directive.first,
           "' is ignored when delivered via a <meta> element."}));
      continue;
    }

    switch (directive_name) {
      case CSPDirectiveName::kBaseURI:
      case CSPDirectiveName::kChildSrc:
      case CSPDirectiveName::kConnectSrc:
      case CSPDirectiveName::kDefaultSrc:
      case CSPDirectiveName::kFencedFrameSrc:
      case CSPDirectiveName::kFontSrc:
      case CSPDirectiveName::kFormAction:
      case CSPDirectiveName::kFrameAncestors:
      case CSPDirectiveName::kFrameSrc:
      case CSPDirectiveName::kImgSrc:
      case CSPDirectiveName::kManifestSrc:
      case CSPDirectiveName::kMediaSrc:
      case CSPDirectiveName::kObjectSrc:
      case CSPDirectiveName::kScriptSrc:
      case CSPDirectiveName::kScriptSrcV2:
      case CSPDirectiveName::kScriptSrcAttr:
      case CSPDirectiveName::kScriptSrcElem:
      case CSPDirectiveName::kStyleSrc:
      case CSPDirectiveName::kStyleSrcAttr:
      case CSPDirectiveName::kStyleSrcElem:
      case CSPDirectiveName::kWorkerSrc:
        out.directives[directive_name] = ParseSourceList(
            directive_name, directive.second, out.parsing_errors);
        break;
      case CSPDirectiveName::kSandbox: {
        const SandboxPolicy sandbox = ParseSandboxPolicy(directive.second);
        out.sandbox = sandbox.flags;
        if (!sandbox.error_message.empty()) {
          out.parsing_errors.push_back(
              base::StrCat({"Error while parsing the 'sandbox' Content "
                            "Security Policy directive: ",
                            sandbox.error_message}));
        }
        break;
      }
      case CSPDirectiveName::kUpgradeInsecureRequests:
        out.upgrade_insecure_requests = true;
        WarnIfDirectiveValueNotEmpty(directive, out.parsing_errors);
        break;
      case CSPDirectiveName::kTreatAsPublicAddress:
        out.treat_as_public_address = true;
        WarnIfDirectiveValueNotEmpty(directive, out.parsing_errors);
        break;
      case CSPDirectiveName::kRequireTrustedTypesFor:
        out.require_trusted_types_for =
            ParseRequireTrustedTypesFor(directive.second, out.parsing_errors);
        break;
      case CSPDirectiveName::kTrustedTypes:
        out.trusted_types =
            ParseTrustedTypes(directive.second, out.parsing_errors);
        break;
      case CSPDirectiveName::kBlockAllMixedContent:
        out.block_all_mixed_content = true;
        WarnIfDirectiveValueNotEmpty(directive, out.parsing_errors);
        break;
      case CSPDirectiveName::kReportTo:
        out.use_reporting_api = true;
        out.report_endpoints.clear();
        ParseReportDirective(base_url, directive.second, out.use_reporting_api,
                             &out.report_endpoints, out.parsing_errors);
        break;
      case CSPDirectiveName::kReportURI:
        if (!out.use_reporting_api) {
          ParseReportDirective(base_url, directive.second,
                               out.use_reporting_api, &out.report_endpoints,
                               out.parsing_errors);
        }
        break;
      case CSPDirectiveName::kUnknown:
        break;
    }
  }
}

// Whether `policy` is one that `check_csp_disposition` checks.
bool ShouldCheckPolicy(const ContentSecurityPolicy& policy,
                       CSPContext::CheckCSPDisposition check_csp_disposition) {
  switch (check_csp_disposition) {
    case CSPContext::CheckCSPDisposition::kCheckReportOnlyCsp:
      return policy.header.type == ContentSecurityPolicyType::kReport;
    case CSPContext::CheckCSPDisposition::kCheckEnforcedCsp:
      return policy.header.type == ContentSecurityPolicyType::kEnforce;
    case CSPContext::CheckCSPDisposition::kCheckAllCsp:
      return true;
  }
  NOTREACHED();
}

}  // namespace

ContentSecurityPolicyHeader::ContentSecurityPolicyHeader() = default;
ContentSecurityPolicyHeader::ContentSecurityPolicyHeader(
    std::string header_value,
    ContentSecurityPolicyType type,
    ContentSecurityPolicySource source)
    : header_value(std::move(header_value)), type(type), source(source) {}
ContentSecurityPolicyHeader::ContentSecurityPolicyHeader(
    const ContentSecurityPolicyHeader&) = default;
ContentSecurityPolicyHeader::ContentSecurityPolicyHeader(
    ContentSecurityPolicyHeader&&) = default;
ContentSecurityPolicyHeader& ContentSecurityPolicyHeader::operator=(
    const ContentSecurityPolicyHeader&) = default;
ContentSecurityPolicyHeader& ContentSecurityPolicyHeader::operator=(
    ContentSecurityPolicyHeader&&) = default;
ContentSecurityPolicyHeader::~ContentSecurityPolicyHeader() = default;

IntegrityMetadata::IntegrityMetadata() = default;
IntegrityMetadata::IntegrityMetadata(IntegrityAlgorithm algorithm,
                                     std::vector<uint8_t> value)
    : algorithm(algorithm), value(std::move(value)) {}
IntegrityMetadata::IntegrityMetadata(const IntegrityMetadata&) = default;
IntegrityMetadata::IntegrityMetadata(IntegrityMetadata&&) = default;
IntegrityMetadata& IntegrityMetadata::operator=(const IntegrityMetadata&) =
    default;
IntegrityMetadata& IntegrityMetadata::operator=(IntegrityMetadata&&) = default;
IntegrityMetadata::~IntegrityMetadata() = default;

CSPSource::CSPSource() = default;
CSPSource::CSPSource(std::string scheme,
                     std::string host,
                     int port,
                     std::string path,
                     bool is_host_wildcard,
                     bool is_port_wildcard)
    : scheme(std::move(scheme)),
      host(std::move(host)),
      port(port),
      path(std::move(path)),
      is_host_wildcard(is_host_wildcard),
      is_port_wildcard(is_port_wildcard) {}
CSPSource::CSPSource(const CSPSource&) = default;
CSPSource::CSPSource(CSPSource&&) = default;
CSPSource& CSPSource::operator=(const CSPSource&) = default;
CSPSource& CSPSource::operator=(CSPSource&&) = default;
CSPSource::~CSPSource() = default;

CSPSourceList::CSPSourceList() = default;
CSPSourceList::CSPSourceList(const CSPSourceList&) = default;
CSPSourceList::CSPSourceList(CSPSourceList&&) = default;
CSPSourceList& CSPSourceList::operator=(const CSPSourceList&) = default;
CSPSourceList& CSPSourceList::operator=(CSPSourceList&&) = default;
CSPSourceList::~CSPSourceList() = default;

CSPTrustedTypes::CSPTrustedTypes() = default;
CSPTrustedTypes::CSPTrustedTypes(const CSPTrustedTypes&) = default;
CSPTrustedTypes::CSPTrustedTypes(CSPTrustedTypes&&) = default;
CSPTrustedTypes& CSPTrustedTypes::operator=(const CSPTrustedTypes&) = default;
CSPTrustedTypes& CSPTrustedTypes::operator=(CSPTrustedTypes&&) = default;
CSPTrustedTypes::~CSPTrustedTypes() = default;

ContentSecurityPolicy::ContentSecurityPolicy() = default;
ContentSecurityPolicy::ContentSecurityPolicy(const ContentSecurityPolicy&) =
    default;
ContentSecurityPolicy::ContentSecurityPolicy(ContentSecurityPolicy&&) = default;
ContentSecurityPolicy& ContentSecurityPolicy::operator=(
    const ContentSecurityPolicy&) = default;
ContentSecurityPolicy& ContentSecurityPolicy::operator=(
    ContentSecurityPolicy&&) = default;
ContentSecurityPolicy::~ContentSecurityPolicy() = default;

SourceLocation::SourceLocation() = default;
SourceLocation::SourceLocation(const SourceLocation&) = default;
SourceLocation::SourceLocation(SourceLocation&&) = default;
SourceLocation& SourceLocation::operator=(const SourceLocation&) = default;
SourceLocation& SourceLocation::operator=(SourceLocation&&) = default;
SourceLocation::~SourceLocation() = default;

CSPViolation::CSPViolation() = default;
CSPViolation::CSPViolation(const CSPViolation&) = default;
CSPViolation::CSPViolation(CSPViolation&&) = default;
CSPViolation& CSPViolation::operator=(const CSPViolation&) = default;
CSPViolation& CSPViolation::operator=(CSPViolation&&) = default;
CSPViolation::~CSPViolation() = default;

CSPSourceList ParseSourceList(CSPDirectiveName directive_name,
                              std::string_view directive_value,
                              std::vector<std::string>& parsing_errors) {
  const std::string_view value =
      base::TrimString(directive_value, kCspWhitespace, base::TRIM_ALL);

  CSPSourceList directive;
  if (base::EqualsCaseInsensitiveASCII(value, "'none'")) {
    return directive;
  }

  const std::vector<std::string_view> tokens = base::SplitStringPiece(
      value, kCspWhitespace, base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);

  bool contains_none = false;
  for (const std::string_view expression : tokens) {
    if (base::EqualsCaseInsensitiveASCII(expression, "'none'")) {
      contains_none = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'self'")) {
      directive.allow_self = true;
      continue;
    }
    if (expression == "*") {
      directive.allow_star = true;
      continue;
    }

    if (ToCSPDirectiveName(expression) != CSPDirectiveName::kUnknown) {
      parsing_errors.push_back(base::StrCat(
          {"The Content-Security-Policy directive '", ToString(directive_name),
           "' contains '", expression,
           "' as a source expression. Did you want to add it as a directive "
           "and forget a semicolon?"}));
    }

    // No directive is script-src-v2, which takes no source of these.
    CSPSource csp_source;
    if (ParseSource(directive_name, expression, &csp_source, parsing_errors)) {
      directive.sources.push_back(std::move(csp_source));
      continue;
    }

    if (directive_name == CSPDirectiveName::kFrameAncestors) {
      // frame-ancestors supports nothing else.
      parsing_errors.push_back(
          base::StrCat({"The Content-Security-Policy directive "
                        "'frame-ancestors' does not support the source "
                        "expression '",
                        expression, "'"}));
      continue;
    }

    if (base::EqualsCaseInsensitiveASCII(expression, "'unsafe-inline'")) {
      directive.allow_inline = true;
      continue;
    }

    if (base::EqualsCaseInsensitiveASCII(expression,
                                         "'inline-speculation-rules'")) {
      if (directive_name == CSPDirectiveName::kScriptSrc ||
          directive_name == CSPDirectiveName::kScriptSrcElem) {
        directive.allow_inline_speculation_rules = true;
      } else {
        parsing_errors.push_back(base::StrCat(
            {"The Content-Security-Policy directive '",
             ToString(directive_name), "' contains '", expression,
             "' as a source expression that is permitted only for "
             "'script-src' and 'script-src-elem' directives. It will be "
             "ignored."}));
      }
      continue;
    }

    if (base::EqualsCaseInsensitiveASCII(expression, "'unsafe-eval'")) {
      directive.allow_eval = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'wasm-eval'")) {
      directive.allow_wasm_eval = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'wasm-unsafe-eval'")) {
      directive.allow_wasm_unsafe_eval = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'strict-dynamic'")) {
      directive.allow_dynamic = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'unsafe-hashes'")) {
      directive.allow_unsafe_hashes = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'report-sha256'")) {
      directive.report_hash_algorithm = StrongestHashAlgorithm(
          directive.report_hash_algorithm, IntegrityAlgorithm::kSha256);
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'report-sha384'")) {
      directive.report_hash_algorithm = StrongestHashAlgorithm(
          directive.report_hash_algorithm, IntegrityAlgorithm::kSha384);
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'report-sha512'")) {
      directive.report_hash_algorithm = IntegrityAlgorithm::kSha512;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'report-sample'")) {
      directive.report_sample = true;
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'trusted-types-eval'")) {
      directive.allow_trusted_types_eval = true;
      continue;
    }

    std::string nonce;
    if (ParseNonce(expression, &nonce)) {
      directive.nonces.push_back(std::move(nonce));
      continue;
    }

    IntegrityMetadata hash;
    if (ParseHash(expression, &hash)) {
      directive.hashes.push_back(std::move(hash));
      continue;
    }

    // Chrome 157 has ScriptSrcHashesV1 on, so every source list takes URL
    // hashes, 'strict-dynamic-url' and eval hashes.
    IntegrityMetadata url_hash;
    if (ParseURLHash(expression, &url_hash)) {
      directive.url_hashes.push_back(std::move(url_hash));
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(expression, "'strict-dynamic-url'")) {
      directive.allow_dynamic_url = true;
      continue;
    }
    IntegrityMetadata eval_hash;
    if (ParseEvalHash(expression, &eval_hash)) {
      directive.eval_hashes.push_back(std::move(eval_hash));
      continue;
    }

    // A source expression of none of these is ignored.
    parsing_errors.push_back(base::StrCat(
        {"The source list for the Content Security Policy directive '",
         ToString(directive_name), "' contains an invalid source: '",
         expression, "'. It will be ignored."}));
  }

  if (contains_none && std::ranges::any_of(tokens, [](std::string_view token) {
        return !base::EqualsCaseInsensitiveASCII(token, "'report-sample'") &&
               !base::EqualsCaseInsensitiveASCII(token, "'none'");
      })) {
    parsing_errors.push_back(base::StrCat(
        {"The Content-Security-Policy directive '", ToString(directive_name),
         "' contains the keyword 'none' alongside with other source "
         "expressions. The keyword 'none' must be the only source expression "
         "in the directive value, otherwise it is ignored."}));
  }

  return directive;
}

CSPCheckResult::CSPCheckResult(bool allowed)
    : CSPCheckResult(allowed, allowed) {}

CSPCheckResult& CSPCheckResult::operator&=(const CSPCheckResult& other) {
  allowed_ &= other.allowed_;
  allowed_if_wildcard_does_not_match_ws_ &=
      other.allowed_if_wildcard_does_not_match_ws_;
  return *this;
}

bool CSPCheckResult::operator==(const CSPCheckResult& other) const {
  return allowed_ == other.allowed_ &&
         allowed_if_wildcard_does_not_match_ws_ ==
             other.allowed_if_wildcard_does_not_match_ws_;
}

CSPCheckResult::operator bool() const {
  return IsAllowed();
}

CSPCheckResult CSPCheckResult::Allowed() {
  return CSPCheckResult(true);
}

CSPCheckResult CSPCheckResult::Blocked() {
  return CSPCheckResult(false);
}

CSPCheckResult CSPCheckResult::AllowedOnlyIfWildcardMatchesWs() {
  return CSPCheckResult(true, false);
}

bool CSPCheckResult::WouldBlockIfWildcardDoesNotMatchWs() const {
  return allowed_ != allowed_if_wildcard_does_not_match_ws_;
}

bool CSPCheckResult::IsAllowed() const {
  return allowed_;
}

CSPCheckResult::CSPCheckResult(bool allowed,
                               bool allowed_if_wildcard_does_not_match_ws)
    : allowed_(allowed),
      allowed_if_wildcard_does_not_match_ws_(
          allowed_if_wildcard_does_not_match_ws) {}

CSPContext::CSPContext() = default;
CSPContext::~CSPContext() = default;

CSPCheckResult CSPContext::IsAllowedByCsp(
    const std::vector<ContentSecurityPolicy>& policies,
    CSPDirectiveName directive_name,
    const GURL& url,
    const GURL& url_before_redirects,
    bool has_followed_redirect,
    const SourceLocation& source_location,
    CheckCSPDisposition check_csp_disposition) {
  CSPCheckResult result = CSPCheckResult::Allowed();
  for (const ContentSecurityPolicy& policy : policies) {
    if (ShouldCheckPolicy(policy, check_csp_disposition)) {
      result &= CheckContentSecurityPolicy(
          policy, directive_name, url, url_before_redirects,
          has_followed_redirect, this, source_location);
    }
  }
  DCHECK(result.IsAllowed() ||
         check_csp_disposition != CheckCSPDisposition::kCheckReportOnlyCsp);
  return result;
}

void CSPContext::ReportContentSecurityPolicyViolation(CSPViolation violation) {}

void CSPContext::SanitizeDataForUseInCspViolation(
    CSPDirectiveName directive,
    GURL* blocked_url,
    SourceLocation* source_location) const {}

bool CSPContext::SchemeShouldBypassCSP(std::string_view scheme) {
  // url::GetCSPBypassingSchemes() in place of Blink's SchemeRegistry, as in
  // Chrome's browser.
  return std::ranges::contains(url::GetCSPBypassingSchemes(), scheme);
}

CSPDirectiveName CSPFallbackDirective(CSPDirectiveName directive,
                                      CSPDirectiveName original_directive) {
  switch (directive) {
    case CSPDirectiveName::kConnectSrc:
    case CSPDirectiveName::kFontSrc:
    case CSPDirectiveName::kImgSrc:
    case CSPDirectiveName::kManifestSrc:
    case CSPDirectiveName::kMediaSrc:
    case CSPDirectiveName::kObjectSrc:
    case CSPDirectiveName::kScriptSrc:
    case CSPDirectiveName::kScriptSrcV2:
    case CSPDirectiveName::kStyleSrc:
      return CSPDirectiveName::kDefaultSrc;

    case CSPDirectiveName::kScriptSrcAttr:
    case CSPDirectiveName::kScriptSrcElem:
      return CSPDirectiveName::kScriptSrc;

    case CSPDirectiveName::kStyleSrcAttr:
    case CSPDirectiveName::kStyleSrcElem:
      return CSPDirectiveName::kStyleSrc;

    case CSPDirectiveName::kFencedFrameSrc:
      return CSPDirectiveName::kFrameSrc;

    case CSPDirectiveName::kFrameSrc:
    case CSPDirectiveName::kWorkerSrc:
      return CSPDirectiveName::kChildSrc;

    // worker-src > child-src > script-src > default-src, but
    // frame-src > child-src > default-src, which is child-src's own.
    case CSPDirectiveName::kChildSrc:
      if (original_directive == CSPDirectiveName::kWorkerSrc) {
        return CSPDirectiveName::kScriptSrc;
      }
      return CSPDirectiveName::kDefaultSrc;

    case CSPDirectiveName::kBaseURI:
    case CSPDirectiveName::kBlockAllMixedContent:
    case CSPDirectiveName::kDefaultSrc:
    case CSPDirectiveName::kFormAction:
    case CSPDirectiveName::kFrameAncestors:
    case CSPDirectiveName::kReportTo:
    case CSPDirectiveName::kReportURI:
    case CSPDirectiveName::kRequireTrustedTypesFor:
    case CSPDirectiveName::kSandbox:
    case CSPDirectiveName::kTreatAsPublicAddress:
    case CSPDirectiveName::kTrustedTypes:
    case CSPDirectiveName::kUpgradeInsecureRequests:
      return CSPDirectiveName::kUnknown;
    case CSPDirectiveName::kUnknown:
      NOTREACHED();
  }
  NOTREACHED();
}

std::vector<std::pair<std::string_view, ContentSecurityPolicyType>>
ContentSecurityPolicyHeaderValues(std::string_view lines) {
  // HttpResponseHeaders::EnumerateHeader() of each name in turn, whose values
  // are each line's.
  std::vector<std::pair<std::string_view, ContentSecurityPolicyType>> values;
  for (const ContentSecurityPolicyType type :
       {ContentSecurityPolicyType::kEnforce,
        ContentSecurityPolicyType::kReport}) {
    const std::string_view name = type == ContentSecurityPolicyType::kReport
                                      ? "content-security-policy-report-only"
                                      : "content-security-policy";
    for (std::string_view line : base::SplitStringPiece(
             lines, "\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      // A line ends with CRLF as the library has it, or LF as a Page does.
      line = base::TrimString(line, "\r", base::TRIM_TRAILING);
      const size_t colon = line.find(':');
      if (colon != std::string_view::npos &&
          base::EqualsCaseInsensitiveASCII(
              base::TrimWhitespaceASCII(line.substr(0, colon), base::TRIM_ALL),
              name)) {
        values.emplace_back(line.substr(colon + 1), type);
      }
    }
  }
  return values;
}

void AddContentSecurityPolicyFromHeaders(
    std::string_view lines,
    const GURL& base_url,
    std::vector<ContentSecurityPolicy>& out) {
  for (const auto& [value, type] : ContentSecurityPolicyHeaderValues(lines)) {
    std::ranges::move(
        ParseContentSecurityPolicies(
            value, type, ContentSecurityPolicySource::kHTTP, base_url),
        std::back_inserter(out));
  }
}

std::vector<ContentSecurityPolicy> ParseContentSecurityPolicies(
    std::string_view header_value,
    ContentSecurityPolicyType type,
    ContentSecurityPolicySource source,
    const GURL& base_url) {
  std::vector<ContentSecurityPolicy> out;
  // Lines of the same header may be joined with commas (RFC 7230, section
  // 3.2.2), so each part between commas is a policy of its own.
  for (const std::string_view header : SplitAndTrim(header_value, ",")) {
    ContentSecurityPolicy policy;
    AddContentSecurityPolicyFromHeader(header, type, source, base_url, policy);
    out.push_back(std::move(policy));
  }
  return out;
}

bool ParseSource(CSPDirectiveName directive_name,
                 std::string_view expression,
                 CSPSource* csp_source,
                 std::vector<std::string>& parsing_errors) {
  size_t position = expression.find_first_of(":/");
  if (position != std::string_view::npos && expression[position] == ':') {
    // scheme:
    //       ^
    if (position + 1 == expression.size()) {
      return ParseScheme(expression.substr(0, position), csp_source);
    }
    if (expression[position + 1] == '/') {
      // scheme://
      //       ^
      if (position + 2 >= expression.size() ||
          expression[position + 2] != '/') {
        return false;
      }
      if (!ParseScheme(expression.substr(0, position), csp_source)) {
        return false;
      }
      expression = expression.substr(position + 3);
      position = expression.find_first_of(":/");
    }
  }

  // host
  //     ^
  if (!ParseHost(expression.substr(0, position), csp_source)) {
    return false;
  }

  // Neither a port nor a path.
  if (position == std::string_view::npos) {
    return true;
  }

  expression = expression.substr(position);

  // :\d*
  // ^
  if (expression[0] == ':') {
    const size_t port_end = expression.find('/');
    const std::string_view port = expression.substr(
        1, port_end == std::string_view::npos ? std::string_view::npos
                                              : port_end - 1);
    if (!ParsePort(port, csp_source)) {
      return false;
    }
    if (port_end == std::string_view::npos) {
      return true;
    }
    expression = expression.substr(port_end);
  }

  // /
  // ^
  if (expression.empty()) {
    return true;
  }

  // A path with a query or a fragment parses, with a warning.
  position = expression.find_first_of("#?");
  const bool path_parsed =
      ParsePath(expression.substr(0, position), csp_source);
  if (path_parsed && position != std::string_view::npos) {
    parsing_errors.push_back(base::StrCat(
        {"The source list for Content Security Policy directive '",
         ToString(directive_name),
         "' contains a source with an invalid path: '", expression, "'. ",
         expression[position] == '?'
             ? "The query component, including the '?', will be ignored."
             : "The fragment identifier, including the '#', will be "
               "ignored."}));
  }
  return path_parsed;
}

CSPCheckResult CheckContentSecurityPolicy(
    const ContentSecurityPolicy& policy,
    CSPDirectiveName directive_name,
    const GURL& url,
    const GURL& url_before_redirects,
    bool has_followed_redirect,
    CSPContext* context,
    const SourceLocation& source_location) {
  if (ShouldBypassContentSecurityPolicy(context, directive_name, url)) {
    return CSPCheckResult::Allowed();
  }

  for (CSPDirectiveName effective_directive_name = directive_name;
       effective_directive_name != CSPDirectiveName::kUnknown;
       effective_directive_name =
           CSPFallbackDirective(effective_directive_name, directive_name)) {
    const auto directive = policy.directives.find(effective_directive_name);
    if (directive == policy.directives.end()) {
      continue;
    }

    const CSPCheckResult result = CheckCSPSourceList(
        directive->second, url, policy.self_origin, has_followed_redirect);
    if (!result) {
      ReportViolation(
          context, policy, effective_directive_name, directive_name,
          directive_name == CSPDirectiveName::kFrameSrc ||
                  directive_name == CSPDirectiveName::kFencedFrameSrc
              ? url
              : url_before_redirects,
          source_location);
    }
    return policy.header.type == ContentSecurityPolicyType::kReport
               ? CSPCheckResult::Allowed()
               : result;
  }
  return CSPCheckResult::Allowed();
}

bool ShouldUpgradeInsecureRequest(
    const std::vector<ContentSecurityPolicy>& policies) {
  return std::ranges::any_of(policies, [](const ContentSecurityPolicy& policy) {
    return policy.upgrade_insecure_requests;
  });
}

bool ShouldTreatAsPublicAddress(
    const std::vector<ContentSecurityPolicy>& policies) {
  return std::ranges::any_of(policies, [](const ContentSecurityPolicy& policy) {
    return policy.treat_as_public_address;
  });
}

void UpgradeInsecureRequest(GURL* url) {
  // Only an http: URL that is not potentially trustworthy, such as
  // http://127.0.0.1, is upgraded.
  if (!url->SchemeIs(url::kHttpScheme) || IsUrlPotentiallyTrustworthy(*url)) {
    return;
  }
  // The scheme takes the port from 80 to 443 with it.
  GURL::Replacements replacements;
  replacements.SetSchemeStr(url::kHttpsScheme);
  *url = url->ReplaceComponents(replacements);
}

std::string ToString(CSPDirectiveName name) {
  switch (name) {
    case CSPDirectiveName::kBaseURI:
      return "base-uri";
    case CSPDirectiveName::kBlockAllMixedContent:
      return "block-all-mixed-content";
    case CSPDirectiveName::kChildSrc:
      return "child-src";
    case CSPDirectiveName::kConnectSrc:
      return "connect-src";
    case CSPDirectiveName::kDefaultSrc:
      return "default-src";
    case CSPDirectiveName::kFencedFrameSrc:
      return "fenced-frame-src";
    case CSPDirectiveName::kFrameAncestors:
      return "frame-ancestors";
    case CSPDirectiveName::kFrameSrc:
      return "frame-src";
    case CSPDirectiveName::kFontSrc:
      return "font-src";
    case CSPDirectiveName::kFormAction:
      return "form-action";
    case CSPDirectiveName::kImgSrc:
      return "img-src";
    case CSPDirectiveName::kManifestSrc:
      return "manifest-src";
    case CSPDirectiveName::kMediaSrc:
      return "media-src";
    case CSPDirectiveName::kObjectSrc:
      return "object-src";
    case CSPDirectiveName::kReportURI:
      return "report-uri";
    case CSPDirectiveName::kRequireTrustedTypesFor:
      return "require-trusted-types-for";
    case CSPDirectiveName::kSandbox:
      return "sandbox";
    case CSPDirectiveName::kScriptSrc:
      return "script-src";
    case CSPDirectiveName::kScriptSrcV2:
      return "script-src-v2";
    case CSPDirectiveName::kScriptSrcAttr:
      return "script-src-attr";
    case CSPDirectiveName::kScriptSrcElem:
      return "script-src-elem";
    case CSPDirectiveName::kStyleSrc:
      return "style-src";
    case CSPDirectiveName::kStyleSrcAttr:
      return "style-src-attr";
    case CSPDirectiveName::kStyleSrcElem:
      return "style-src-elem";
    case CSPDirectiveName::kUpgradeInsecureRequests:
      return "upgrade-insecure-requests";
    case CSPDirectiveName::kTreatAsPublicAddress:
      return "treat-as-public-address";
    case CSPDirectiveName::kTrustedTypes:
      return "trusted-types";
    case CSPDirectiveName::kWorkerSrc:
      return "worker-src";
    case CSPDirectiveName::kReportTo:
      return "report-to";
    case CSPDirectiveName::kUnknown:
      return "";
  }
  NOTREACHED();
}

namespace {

// The source list that `policy` gives `directive`, its own or a fallback's,
// with the directive that it is of, or kUnknown and null for none.
std::pair<CSPDirectiveName, const CSPSourceList*> GetSourceList(
    CSPDirectiveName directive,
    const ContentSecurityPolicy& policy) {
  for (CSPDirectiveName effective_directive = directive;
       effective_directive != CSPDirectiveName::kUnknown;
       effective_directive =
           CSPFallbackDirective(effective_directive, directive)) {
    const auto value = policy.directives.find(effective_directive);
    if (value != policy.directives.end()) {
      return std::make_pair(effective_directive, &value->second);
    }
  }
  return std::make_pair(CSPDirectiveName::kUnknown, nullptr);
}

}  // namespace

OriginOrWildcardHeaderValue::OriginOrWildcardHeaderValue() = default;
OriginOrWildcardHeaderValue::OriginOrWildcardHeaderValue(
    const OriginOrWildcardHeaderValue&) = default;
OriginOrWildcardHeaderValue::OriginOrWildcardHeaderValue(
    OriginOrWildcardHeaderValue&&) = default;
OriginOrWildcardHeaderValue& OriginOrWildcardHeaderValue::operator=(
    const OriginOrWildcardHeaderValue&) = default;
OriginOrWildcardHeaderValue& OriginOrWildcardHeaderValue::operator=(
    OriginOrWildcardHeaderValue&&) = default;
OriginOrWildcardHeaderValue::~OriginOrWildcardHeaderValue() = default;

// static
OriginOrWildcardHeaderValue OriginOrWildcardHeaderValue::NewAllowStar() {
  OriginOrWildcardHeaderValue value;
  value.tag = Tag::kAllowStar;
  return value;
}

// static
OriginOrWildcardHeaderValue OriginOrWildcardHeaderValue::NewOrigin(
    url::Origin origin) {
  OriginOrWildcardHeaderValue value;
  value.tag = Tag::kOrigin;
  value.origin = std::move(origin);
  return value;
}

// static
OriginOrWildcardHeaderValue OriginOrWildcardHeaderValue::NewErrorMessage(
    std::string message) {
  OriginOrWildcardHeaderValue value;
  value.tag = Tag::kErrorMessage;
  value.error_message = std::move(message);
  return value;
}

std::optional<OriginOrWildcardHeaderValue> ParseAllowCSPFromHeader(
    const std::optional<std::string>& allow_csp_from) {
  if (!allow_csp_from) {
    return std::nullopt;
  }

  const std::string_view trimmed =
      base::TrimWhitespaceASCII(*allow_csp_from, base::TRIM_ALL);

  if (trimmed == "*") {
    return OriginOrWildcardHeaderValue::NewAllowStar();
  }

  const GURL parsed_url(trimmed);
  if (!parsed_url.is_valid()) {
    return OriginOrWildcardHeaderValue::NewErrorMessage(
        "The 'Allow-CSP-From' header contains neither '*' nor a valid origin.");
  }
  return OriginOrWildcardHeaderValue::NewOrigin(
      url::Origin::Create(parsed_url));
}

bool IsValidRequiredCSPAttr(const std::optional<ContentSecurityPolicy>& policy,
                            const ContentSecurityPolicy* context,
                            std::string& error_message) {
  if (!policy) {
    return false;
  }

  if (!policy->report_endpoints.empty() ||
      // No report directive at all, even without valid endpoints.
      policy->raw_directives.contains(CSPDirectiveName::kReportURI) ||
      policy->raw_directives.contains(CSPDirectiveName::kReportTo)) {
    error_message =
        "The csp attribute cannot contain the directives 'report-to' or "
        "'report-uri'.";
    return false;
  }

  if (context && !Subsumes(*context, base::span_from_ref(*policy))) {
    error_message =
        "The csp attribute Content-Security-Policy is not subsumed by the "
        "frame's parent csp attribute Content-Security-Policy.";
    return false;
  }

  return true;
}

bool Subsumes(const ContentSecurityPolicy& policy_a,
              base::span<const ContentSecurityPolicy> policies_b) {
  if (policy_a.header.type == ContentSecurityPolicyType::kReport) {
    return true;
  }

  if (policy_a.directives.empty()) {
    return true;
  }

  if (policies_b.empty()) {
    return false;
  }

  // The self_origin of each of `policies_b`.
  const CSPSource* origin_b = &policies_b[0].self_origin;

  // The directives of source lists that subsumption looks at.
  // https://w3c.github.io/webappsec-csp/#framework-directive-source-list
  static constexpr CSPDirectiveName kDirectives[] = {
      CSPDirectiveName::kChildSrc,       CSPDirectiveName::kConnectSrc,
      CSPDirectiveName::kFontSrc,        CSPDirectiveName::kFrameSrc,
      CSPDirectiveName::kImgSrc,         CSPDirectiveName::kManifestSrc,
      CSPDirectiveName::kMediaSrc,       CSPDirectiveName::kObjectSrc,
      CSPDirectiveName::kScriptSrc,      CSPDirectiveName::kScriptSrcAttr,
      CSPDirectiveName::kScriptSrcElem,  CSPDirectiveName::kStyleSrc,
      CSPDirectiveName::kStyleSrcAttr,   CSPDirectiveName::kStyleSrcElem,
      CSPDirectiveName::kWorkerSrc,      CSPDirectiveName::kBaseURI,
      CSPDirectiveName::kFrameAncestors, CSPDirectiveName::kFormAction,
      CSPDirectiveName::kFencedFrameSrc};

  return std::ranges::all_of(kDirectives, [&](CSPDirectiveName directive) {
    const auto required = GetSourceList(directive, policy_a);
    if (!required.second) {
      return true;
    }

    // The source lists that the enforced policies of `policies_b` give the
    // directive, their own or a fallback's, such as default-src.
    std::vector<const CSPSourceList*> returned;
    for (const ContentSecurityPolicy& policy_b : policies_b) {
      if (policy_b.header.type == ContentSecurityPolicyType::kReport) {
        continue;
      }

      const auto source_list = GetSourceList(directive, policy_b);
      if (source_list.second) {
        returned.push_back(source_list.second);
      }
    }
    // Upstream leaves sandbox and disown-opener out too.
    return CSPSourceListSubsumes(*required.second, returned, required.first,
                                 origin_b);
  });
}

bool AllowCspFromAllowOrigin(
    const url::Origin& request_origin,
    const OriginOrWildcardHeaderValue* allow_csp_from) {
  if (!allow_csp_from) {
    return false;
  }

  if (allow_csp_from->is_allow_star()) {
    return true;
  }

  return allow_csp_from->is_origin() &&
         request_origin.IsSameOriginWith(allow_csp_from->origin);
}

bool AllowsBlanketEnforcementOfRequiredCSP(
    const url::Origin& request_origin,
    const GURL& response_url,
    const OriginOrWildcardHeaderValue* allow_csp_from,
    ContentSecurityPolicy& required_csp) {
  if (response_url.SchemeIs(url::kAboutScheme) ||
      response_url.SchemeIs(url::kDataScheme) || response_url.SchemeIsFile() ||
      response_url.SchemeIsFileSystem() || response_url.SchemeIsBlob()) {
    required_csp.self_origin = ComputeSelfOrigin(request_origin.GetURL());
    return true;
  }

  if (AllowCspFromAllowOrigin(request_origin, allow_csp_from)) {
    required_csp.self_origin = ComputeSelfOrigin(response_url);
    return true;
  }

  return false;
}

}  // namespace mitto::network
