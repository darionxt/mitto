#include "mitto/frame_ancestors.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "net/http/http_util.h"
#include "url/third_party/mozilla/url_parse.h"
#include "url/url_canon.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace mitto {

namespace {

// The characters that separate and trim the parts of a Content-Security-Policy.
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.cc
constexpr std::string_view kCspWhitespace =
    base::as_string_view(base::kInfraAsciiWhitespace);

// The names that ToCSPDirectiveName() knows, which a source expression that
// is one of them is said to be.
constexpr std::string_view kDirectiveNames[] = {
    "base-uri",        "block-all-mixed-content",
    "child-src",       "connect-src",
    "default-src",     "fenced-frame-src",
    "frame-ancestors", "frame-src",
    "font-src",        "form-action",
    "img-src",         "manifest-src",
    "media-src",       "object-src",
    "report-uri",      "require-trusted-types-for",
    "sandbox",         "script-src",
    "script-src-attr", "script-src-elem",
    "style-src",       "style-src-attr",
    "style-src-elem",  "treat-as-public-address",
    "trusted-types",   "upgrade-insecure-requests",
    "worker-src",      "report-to",
};

// mojom::CSPSource.
struct CspSource {
  std::string scheme;
  std::string host;
  int port = url::PORT_UNSPECIFIED;
  std::string path;
  bool is_host_wildcard = false;
  bool is_port_wildcard = false;
};

// mojom::CSPSourceList, with what frame-ancestors may hold.
struct SourceList {
  bool allow_self = false;
  bool allow_star = false;
  std::vector<CspSource> sources;
};

// A policy's frame-ancestors, the one its parser took, if any, and whether
// the policy only reports.
struct Policy {
  bool report_only = false;
  std::optional<SourceList> frame_ancestors;
};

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

// content_security_policy.cc's SplitAndTrim().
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

bool IsDirectiveValueCharacter(char c) {
  // White space and VCHAR, but not ',' and ';'.
  return std::ranges::contains(kCspWhitespace, c) ||
         (base::IsAsciiPrintable(c) && c != ',' && c != ';');
}

bool IsDirectiveName(std::string_view name) {
  return std::ranges::any_of(kDirectiveNames, [name](std::string_view known) {
    return base::EqualsCaseInsensitiveASCII(name, known);
  });
}

// ParseScheme(), ParseHost(), ParsePort() and ParsePath().
bool ParseScheme(std::string_view scheme, CspSource& source) {
  if (scheme.empty() || !base::IsAsciiAlpha(scheme[0])) {
    return false;
  }
  if (!std::all_of(scheme.begin() + 1, scheme.end(), [](char c) {
        return base::IsAsciiAlpha(c) || base::IsAsciiDigit(c) || c == '+' ||
               c == '-' || c == '.';
      })) {
    return false;
  }
  source.scheme = base::ToLowerASCII(scheme);
  return true;
}

bool ParseHost(std::string_view host, CspSource& source) {
  if (host.empty()) {
    return false;
  }
  if (host[0] == '*') {
    if (host.size() == 1) {
      source.is_host_wildcard = true;
      return true;
    }
    if (host[1] != '.') {
      return false;
    }
    source.is_host_wildcard = true;
    host = host.substr(2);
  }
  if (host.empty()) {
    return false;
  }
  const std::vector<std::string_view> pieces = base::SplitStringPiece(
      host, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  for (size_t i = 0; i < pieces.size(); ++i) {
    // Only a trailing dot is allowed.
    if ((pieces[i].empty() && i + 1 < pieces.size()) ||
        !std::ranges::all_of(pieces[i], [](char c) {
          return base::IsAsciiAlpha(c) || base::IsAsciiDigit(c) || c == '-';
        })) {
      return false;
    }
  }
  source.host = base::ToLowerASCII(host);
  return true;
}

bool ParsePort(std::string_view port, CspSource& source) {
  if (port.empty()) {
    return false;
  }
  if (port == "*") {
    source.is_port_wildcard = true;
    return true;
  }
  if (!std::ranges::all_of(port, base::IsAsciiDigit<char>)) {
    return false;
  }
  return base::StringToInt(port, &source.port);
}

bool ParsePath(std::string_view path, CspSource& source) {
  if (path[0] != '/') {
    return false;
  }
  source.path = url::DecodeUrlEscapeSequences(
      path, url::DecodeUrlMode::kUtf8OrIsomorphic);
  return true;
}

// ParseSource() of a frame-ancestors source expression.
bool ParseSource(std::string_view expression,
                 CspSource& source,
                 Errors& errors) {
  size_t position = expression.find_first_of(":/");
  if (position != std::string_view::npos && expression[position] == ':') {
    // scheme:
    if (position + 1 == expression.size()) {
      return ParseScheme(expression.substr(0, position), source);
    }
    if (expression[position + 1] == '/') {
      // scheme://
      if (position + 2 >= expression.size() ||
          expression[position + 2] != '/') {
        return false;
      }
      if (!ParseScheme(expression.substr(0, position), source)) {
        return false;
      }
      expression = expression.substr(position + 3);
      position = expression.find_first_of(":/");
    }
  }
  if (!ParseHost(expression.substr(0, position), source)) {
    return false;
  }
  if (position == std::string_view::npos) {
    return true;
  }
  expression = expression.substr(position);
  if (expression[0] == ':') {
    const size_t port_end = expression.find('/');
    const std::string_view port = expression.substr(
        1, port_end == std::string_view::npos ? std::string_view::npos
                                              : port_end - 1);
    if (!ParsePort(port, source)) {
      return false;
    }
    if (port_end == std::string_view::npos) {
      return true;
    }
    expression = expression.substr(port_end);
  }
  if (expression.empty()) {
    return true;
  }
  position = expression.find_first_of("#?");
  const bool parsed = ParsePath(expression.substr(0, position), source);
  if (parsed && position != std::string_view::npos) {
    errors.Add(base::StrCat(
        {"The source list for Content Security Policy directive "
         "'frame-ancestors' contains a source with an invalid path: '",
         expression, "'. ",
         expression[position] == '?'
             ? "The query component, including the '?', will be ignored."
             : "The fragment identifier, including the '#', will be "
               "ignored."}));
  }
  return parsed;
}

// ParseSourceList() for frame-ancestors, which holds no keyword but 'self',
// 'none' and *.
SourceList ParseSourceList(std::string_view value, Errors& errors) {
  SourceList list;
  value = base::TrimString(value, kCspWhitespace, base::TRIM_ALL);
  if (base::EqualsCaseInsensitiveASCII(value, "'none'")) {
    return list;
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
      list.allow_self = true;
      continue;
    }
    if (expression == "*") {
      list.allow_star = true;
      continue;
    }
    if (IsDirectiveName(expression)) {
      errors.Add(base::StrCat(
          {"The Content-Security-Policy directive 'frame-ancestors' contains '",
           expression,
           "' as a source expression. Did you want to add it as a directive "
           "and forget a semicolon?"}));
    }
    CspSource source;
    if (ParseSource(expression, source, errors)) {
      list.sources.push_back(std::move(source));
      continue;
    }
    errors.Add(base::StrCat(
        {"The Content-Security-Policy directive 'frame-ancestors' does not "
         "support the source expression '",
         expression, "'"}));
  }
  if (contains_none && std::ranges::any_of(tokens, [](std::string_view token) {
        return !base::EqualsCaseInsensitiveASCII(token, "'report-sample'") &&
               !base::EqualsCaseInsensitiveASCII(token, "'none'");
      })) {
    errors.Add(
        "The Content-Security-Policy directive 'frame-ancestors' contains the "
        "keyword 'none' alongside with other source expressions. The keyword "
        "'none' must be the only source expression in the directive value, "
        "otherwise it is ignored.");
  }
  return list;
}

// AddContentSecurityPolicyFromHeader() of one policy, for its first
// frame-ancestors directive.
Policy ParsePolicy(std::string_view header, bool report_only, Errors& errors) {
  Policy policy;
  policy.report_only = report_only;
  bool seen = false;
  for (const std::string_view directive : SplitAndTrim(header, ";")) {
    const size_t position = directive.find_first_of(kCspWhitespace);
    const std::string_view name = directive.substr(0, position);
    if (!base::EqualsCaseInsensitiveASCII(name, "frame-ancestors")) {
      continue;
    }
    // Its raw directive is the first, whatever its value.
    if (seen) {
      errors.Add(
          base::StrCat({"Ignoring duplicate Content-Security-Policy "
                        "directive '",
                        name, "'."}));
      continue;
    }
    const std::string_view value =
        position == std::string_view::npos
            ? std::string_view()
            : base::TrimString(directive.substr(position + 1), kCspWhitespace,
                               base::TRIM_ALL);
    seen = true;
    if (!std::ranges::all_of(value, IsDirectiveValueCharacter)) {
      errors.Add(base::StrCat(
          {"The value for the Content-Security-Policy directive '", name,
           "' contains one or more invalid characters. In a source "
           "expression, non-whitespace characters outside ASCII 0x21-0x7E "
           "must be Punycode-encoded, as described in RFC 3492 "
           "(https://tools.ietf.org/html/rfc3492), if part of the hostname "
           "and percent-encoded, as described in RFC 3986, section 2.1 "
           "(http://tools.ietf.org/html/rfc3986#section-2.1), if part of the "
           "path."}));
      continue;
    }
    policy.frame_ancestors = ParseSourceList(value, errors);
  }
  return policy;
}

// AddContentSecurityPolicyFromHeaders(): the enforced policies, then the
// report-only ones, each line split at its commas.
std::vector<Policy> ParsePolicies(std::string_view lines, Errors& errors) {
  std::vector<Policy> policies;
  for (const bool report_only : {false, true}) {
    const std::string_view name = report_only
                                      ? "content-security-policy-report-only"
                                      : "content-security-policy";
    for (const std::string_view line : base::SplitStringPieceUsingSubstr(
             lines, "\r\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      const size_t colon = line.find(':');
      if (colon == std::string_view::npos ||
          !base::EqualsCaseInsensitiveASCII(
              base::TrimWhitespaceASCII(line.substr(0, colon), base::TRIM_ALL),
              name)) {
        continue;
      }
      for (const std::string_view header :
           SplitAndTrim(line.substr(colon + 1), ",")) {
        policies.push_back(ParsePolicy(header, report_only, errors));
      }
    }
  }
  return policies;
}

// csp_source.cc's matching of a source against a URL.
// Upstream: services/network/public/cpp/content_security_policy/csp_source.cc
enum class PortMatch {
  kNotMatching,
  kMatchingWildcard,
  kMatchingUpgrade,
  kMatchingExact
};
enum class SchemeMatch { kNotMatching, kMatchingUpgrade, kMatchingExact };

SchemeMatch MatchScheme(const std::string& allowed, const std::string& scheme) {
  if (allowed == scheme) {
    return SchemeMatch::kMatchingExact;
  }
  if ((allowed == url::kHttpScheme && scheme == url::kHttpsScheme) ||
      (allowed == url::kWsScheme && scheme == url::kWssScheme)) {
    return SchemeMatch::kMatchingUpgrade;
  }
  return SchemeMatch::kNotMatching;
}

SchemeMatch SourceAllowScheme(const CspSource& source,
                              const GURL& url,
                              const CspSource& self) {
  if (source.scheme.empty() && self.scheme.empty()) {
    return SchemeMatch::kNotMatching;
  }
  return MatchScheme(source.scheme.empty() ? self.scheme : source.scheme,
                     url.GetScheme());
}

bool SourceAllowHost(const CspSource& source, const GURL& url) {
  const std::string host = url.IsStandard() ? url.GetHost() : std::string();
  if (source.is_host_wildcard) {
    return source.host.empty() || base::EndsWith(host, "." + source.host);
  }
  return host == source.host;
}

PortMatch SourceAllowPort(const CspSource& source, const GURL& url) {
  int port = url.EffectiveIntPort();
  const std::string scheme = url.GetScheme();
  if (source.is_port_wildcard) {
    return PortMatch::kMatchingWildcard;
  }
  if (source.port == port) {
    return source.port == url::PORT_UNSPECIFIED ? PortMatch::kMatchingWildcard
                                                : PortMatch::kMatchingExact;
  }
  if (source.port == url::PORT_UNSPECIFIED &&
      url::DefaultPortForScheme(scheme) == port) {
    return PortMatch::kMatchingWildcard;
  }
  if (port == url::PORT_UNSPECIFIED &&
      source.port == url::DefaultPortForScheme(scheme)) {
    return PortMatch::kMatchingWildcard;
  }
  const int source_port = source.port == url::PORT_UNSPECIFIED
                              ? url::DefaultPortForScheme(source.scheme)
                              : source.port;
  if (port == url::PORT_UNSPECIFIED) {
    port = url::DefaultPortForScheme(scheme);
  }
  return source_port == 80 && port == 443 ? PortMatch::kMatchingUpgrade
                                          : PortMatch::kNotMatching;
}

bool SourceAllowPath(const CspSource& source,
                     const GURL& url,
                     bool redirected) {
  if (redirected) {
    return true;
  }
  const std::string path = url::DecodeUrlEscapeSequences(
      url.GetPath(), url::DecodeUrlMode::kUtf8OrIsomorphic);
  if (source.path.empty() || (source.path == "/" && path.empty())) {
    return true;
  }
  if (source.path.ends_with('/')) {
    return path.starts_with(source.path);
  }
  return source.path == path;
}

// CheckCSPSource() in a Content-Security-Policy, where an upgrade counts.
bool CheckSource(const CspSource& source,
                 const GURL& url,
                 const CspSource& self,
                 bool redirected) {
  if (source.host.empty() && !source.is_host_wildcard) {
    return SourceAllowScheme(source, url, self) != SchemeMatch::kNotMatching;
  }
  const PortMatch port = SourceAllowPort(source, url);
  const SchemeMatch scheme = SourceAllowScheme(source, url, self);
  if (scheme == SchemeMatch::kMatchingUpgrade &&
      port != PortMatch::kMatchingUpgrade &&
      port != PortMatch::kMatchingWildcard) {
    return false;
  }
  if (port == PortMatch::kMatchingUpgrade &&
      scheme != SchemeMatch::kMatchingUpgrade) {
    return false;
  }
  return scheme != SchemeMatch::kNotMatching && SourceAllowHost(source, url) &&
         port != PortMatch::kNotMatching &&
         SourceAllowPath(source, url, redirected);
}

// CheckCSPSourceList().
// Upstream: services/network/public/cpp/content_security_policy/csp_source_list.cc
bool CheckSourceList(const SourceList& list,
                     const GURL& url,
                     const CspSource& self,
                     bool redirected) {
  // * matches HTTP and HTTPS, and the protected resource's scheme.
  if (list.allow_star &&
      (url.SchemeIsHTTPOrHTTPS() ||
       (!self.scheme.empty() && url.SchemeIs(self.scheme)))) {
    return true;
  }
  if (list.allow_self && CheckSource(self, url, self, redirected)) {
    return true;
  }
  return std::ranges::any_of(list.sources, [&](const CspSource& source) {
    return CheckSource(source, url, self, redirected);
  });
}

// ToString() of a source and of a source list, as a violation names them.
std::string SourceToString(const CspSource& source) {
  if (source.host.empty() && !source.is_host_wildcard) {
    return source.scheme + ":";
  }
  std::string text;
  if (!source.scheme.empty()) {
    base::StrAppend(&text, {source.scheme, "://"});
  }
  if (source.is_host_wildcard) {
    base::StrAppend(&text, {source.host.empty() ? "*" : "*." + source.host});
  } else {
    text += source.host;
  }
  if (source.is_port_wildcard) {
    text += ":*";
  }
  if (source.port != url::PORT_UNSPECIFIED) {
    base::StrAppend(&text, {":", base::NumberToString(source.port)});
  }
  return text + source.path;
}

std::string SourceListToString(const SourceList& list) {
  if (!list.allow_self && !list.allow_star && list.sources.empty()) {
    return "'none'";
  }
  if (list.allow_star) {
    return "*";
  }
  std::vector<std::string> parts;
  if (list.allow_self) {
    parts.push_back("'self'");
  }
  for (const CspSource& source : list.sources) {
    parts.push_back(SourceToString(source));
  }
  return base::JoinString(parts, " ");
}

// ReportViolation()'s message for frame-ancestors, which names the
// protected resource's origin.
std::string ViolationMessage(const Policy& policy, const CspSource& self) {
  const GURL blocked_url(SourceToString(self));
  std::string message = base::StrCat(
      {"Framing '", blocked_url.spec(), "' violates the following ",
       policy.report_only ? "report-only " : "",
       "Content Security Policy directive: \"frame-ancestors ",
       SourceListToString(*policy.frame_ancestors), "\". ",
       policy.report_only ? "The violation has been logged, but no further "
                            "action has been taken."
                          : "The request has been blocked."});
  if (policy.frame_ancestors->allow_star) {
    base::StrAppend(
        &message,
        {" Note that '*' matches only URLs with network schemes ('http', "
         "'https', 'ws', 'wss'), or URLs whose scheme matches `self`'s "
         "scheme. The scheme '",
         blocked_url.GetScheme(), ":' must be added explicitly."});
  }
  return message + "\n";
}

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
  Errors parsing_errors(max_document_errors);
  const std::vector<Policy> policies = ParsePolicies(lines, parsing_errors);
  // ComputeSelfOrigin(): the response's scheme, host and port.
  CspSource self;
  self.scheme = url.GetScheme();
  self.host = url.GetHost();
  self.port = url.EffectiveIntPort();
  // EvaluateFrameAncestors(): each ancestor, from the parent up, against each
  // policy, the report-only ones too, until one that an enforced policy
  // blocks.
  for (const url::Origin& ancestor : ancestors) {
    const GURL ancestor_url = ancestor.GetURL();
    bool blocked = false;
    for (const Policy& policy : policies) {
      if (!policy.frame_ancestors ||
          CheckSourceList(*policy.frame_ancestors, ancestor_url, self,
                          redirected)) {
        continue;
      }
      violation(ViolationMessage(policy, self));
      blocked = blocked || !policy.report_only;
    }
    if (blocked) {
      check.blocked = true;
      return check;
    }
  }
  // EvaluateXFrameOptions(), which an enforced frame-ancestors overrides.
  std::string normalized;
  const XFrameOptions xfo = ParseXFrameOptions(lines, normalized);
  const std::string origin = url::Origin::Create(url).GetURL().spec();
  const bool frame_ancestors_enforced =
      std::ranges::any_of(policies, [](const Policy& policy) {
        return !policy.report_only && policy.frame_ancestors;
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
