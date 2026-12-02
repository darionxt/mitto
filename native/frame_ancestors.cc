// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: content/browser/renderer_host/ancestor_throttle.cc
// Upstream: services/network/public/cpp/x_frame_options_parser.cc

#include "mitto/frame_ancestors.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "mitto/content_security_policy.h"
#include "net/http/http_util.h"

namespace mitto {

namespace {

using network::ContentSecurityPolicy;
using network::CSPDirectiveName;

// The characters that separate and trim the parts of a Content-Security-Policy.
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.cc
constexpr std::string_view kCspWhitespace =
    base::as_string_view(base::kInfraAsciiWhitespace);

// The errors that the parser finds, of which the library keeps as many as the
// Page could take, and counts the rest.
class Errors {
 public:
  explicit Errors(size_t cap) : cap_(cap) {}

  void Add(std::string error) {
    if (list_.size() < cap_) {
      list_.push_back(std::move(error));
    } else {
      ++dropped_;
    }
  }
  std::vector<std::string> Take() { return std::move(list_); }
  size_t dropped() const { return dropped_; }

 private:
  const size_t cap_;
  std::vector<std::string> list_;
  size_t dropped_ = 0;
};

// The pieces of `input` between `delimiter`s, without the whitespace around
// them, but for empty ones, as content_security_policy.cc's SplitAndTrim()
// gives them.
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

// A header value's policies, between its commas, each with only its
// frame-ancestors directives, all that this check reads. The Page does not
// parse its documents' policies yet, so the console of a frame's document
// hears only what the parser finds wrong in those, and nothing builds the
// errors of the other directives.
std::string FrameAncestorsDirectives(std::string_view value) {
  std::vector<std::string> policies;
  for (const std::string_view policy : SplitAndTrim(value, ",")) {
    std::vector<std::string_view> directives;
    for (const std::string_view directive : SplitAndTrim(policy, ";")) {
      if (base::EqualsCaseInsensitiveASCII(
              directive.substr(0, directive.find_first_of(kCspWhitespace)),
              "frame-ancestors")) {
        directives.push_back(directive);
      }
    }
    policies.push_back(base::JoinString(directives, ";"));
  }
  return base::JoinString(policies, ",");
}

// The CSPContext of an ancestor's document, RenderFrameHostCSPContext, which
// hears each violation of frame-ancestors for its console.
class AncestorContext final : public network::CSPContext {
 public:
  explicit AncestorContext(base::FunctionRef<void(std::string)> violation)
      : violation_(violation) {}

  void ReportContentSecurityPolicyViolation(
      network::CSPViolation violation) override {
    violation_(std::move(violation.console_message));
  }

 private:
  base::FunctionRef<void(std::string)> violation_;
};

// network::ParseXFrameOptions().
// Upstream: services/network/public/cpp/x_frame_options_parser.cc
enum class XFrameOptions {
  kNone,
  kDeny,
  kSameOrigin,
  kAllowAll,
  kInvalid,
  kConflict
};

XFrameOptions ParseXFrameOptions(std::string_view lines,
                                 std::string& normalized) {
  XFrameOptions result = XFrameOptions::kNone;
  bool seen = false;
  for (const std::string_view line : base::SplitStringPieceUsingSubstr(
           lines, "\r\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos ||
        !base::EqualsCaseInsensitiveASCII(line.substr(0, colon),
                                          "x-frame-options")) {
      continue;
    }
    // GetNormalizedHeader() joins the lines, each without the spaces and
    // tabs around it.
    const std::string_view value =
        base::TrimString(line.substr(colon + 1), " \t", base::TRIM_ALL);
    if (seen) {
      normalized += ", ";
    }
    normalized.append(value);
    seen = true;
    // HttpResponseHeaders keeps each of a line's comma-separated values.
    net::HttpUtil::ValuesIterator values(value, ',',
                                         /*ignore_empty_values=*/false);
    while (values.GetNext()) {
      const std::string_view trimmed =
          base::TrimWhitespaceASCII(values.value(), base::TRIM_ALL);
      XFrameOptions current = XFrameOptions::kInvalid;
      if (base::EqualsCaseInsensitiveASCII(trimmed, "deny")) {
        current = XFrameOptions::kDeny;
      } else if (base::EqualsCaseInsensitiveASCII(trimmed, "allowall")) {
        current = XFrameOptions::kAllowAll;
      } else if (base::EqualsCaseInsensitiveASCII(trimmed, "sameorigin")) {
        current = XFrameOptions::kSameOrigin;
      }
      if (result == XFrameOptions::kNone) {
        result = current;
      } else if (result != current) {
        result = XFrameOptions::kConflict;
      }
    }
  }
  return result;
}

}  // namespace

FrameAncestorsCheck::FrameAncestorsCheck() = default;
FrameAncestorsCheck::FrameAncestorsCheck(FrameAncestorsCheck&&) = default;
FrameAncestorsCheck& FrameAncestorsCheck::operator=(FrameAncestorsCheck&&) =
    default;
FrameAncestorsCheck::~FrameAncestorsCheck() = default;

FrameAncestorsCheck CheckFrameAncestors(
    std::string_view lines,
    const GURL& url,
    bool redirected,
    const std::vector<url::Origin>& ancestors,
    size_t max_document_errors,
    base::FunctionRef<void(std::string)> violation) {
  FrameAncestorsCheck check;
  // The browser takes the policies that the network service parsed from the
  // response, 'self' being the response's origin.
  std::vector<ContentSecurityPolicy> policies;
  for (const auto& [value, type] :
       network::ContentSecurityPolicyHeaderValues(lines)) {
    std::ranges::move(network::ParseContentSecurityPolicies(
                          FrameAncestorsDirectives(value), type,
                          network::ContentSecurityPolicySource::kHTTP, url),
                      std::back_inserter(policies));
  }
  Errors parsing_errors(max_document_errors);
  for (ContentSecurityPolicy& policy : policies) {
    for (std::string& error : policy.parsing_errors) {
      parsing_errors.Add(std::move(error));
    }
    policy.parsing_errors.clear();
  }
  // EvaluateFrameAncestors(): each ancestor, from the parent up, against all
  // policies, the report-only ones too, until one that an enforced policy
  // blocks. A violation goes to the console of the ancestor that fails it.
  for (const url::Origin& ancestor : ancestors) {
    AncestorContext context(violation);
    const network::CSPCheckResult result = context.IsAllowedByCsp(
        policies, CSPDirectiveName::kFrameAncestors, ancestor.GetURL(),
        // The URL before redirects counts for nothing here.
        GURL(), redirected, network::SourceLocation(),
        network::CSPContext::CheckCSPDisposition::kCheckAllCsp);
    if (!result) {
      check.blocked = true;
      return check;
    }
  }
  // EvaluateXFrameOptions(), which an enforced frame-ancestors overrides.
  std::string normalized;
  const XFrameOptions xfo = ParseXFrameOptions(lines, normalized);
  const std::string origin = url::Origin::Create(url).GetURL().spec();
  // HeadersContainFrameAncestorsCSP().
  const bool frame_ancestors_enforced =
      std::ranges::any_of(policies, [](const ContentSecurityPolicy& policy) {
        return policy.header.type ==
                   network::ContentSecurityPolicyType::kEnforce &&
               policy.directives.contains(CSPDirectiveName::kFrameAncestors);
      });
  if (xfo != XFrameOptions::kNone && xfo != XFrameOptions::kAllowAll &&
      !frame_ancestors_enforced) {
    const url::Origin current = url::Origin::Create(url);
    const bool blocks =
        xfo == XFrameOptions::kDeny || xfo == XFrameOptions::kConflict ||
        (xfo == XFrameOptions::kSameOrigin &&
         std::ranges::any_of(ancestors,
                             [&current](const url::Origin& ancestor) {
                               return !ancestor.IsSameOriginWith(current);
                             }));
    if (xfo == XFrameOptions::kConflict) {
      check.document_errors.push_back(base::StrCat(
          {"Refused to display '", origin,
           "' in a frame because it set multiple 'X-Frame-Options' headers "
           "with conflicting values ('",
           normalized, "'). Falling back to 'deny'."}));
    } else if (xfo == XFrameOptions::kInvalid) {
      check.document_errors.push_back(base::StrCat(
          {"Invalid 'X-Frame-Options' header encountered when loading '",
           origin, "': '", normalized,
           "' is not a recognized directive. The header will be ignored."}));
    } else if (blocks) {
      check.document_errors.push_back(base::StrCat(
          {"Refused to display '", origin,
           "' in a frame because it set 'X-Frame-Options' to '",
           xfo == XFrameOptions::kDeny ? "deny" : "sameorigin", "'."}));
    }
    if (blocks) {
      check.blocked = true;
      return check;
    }
  }
  // The document that commits takes the policies, and its console what their
  // parser found wrong.
  std::ranges::move(parsing_errors.Take(),
                    std::back_inserter(check.document_errors));
  check.dropped_document_errors = parsing_errors.dropped();
  return check;
}

}  // namespace mitto
