// Copyright 2019 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A Content-Security-Policy as Chrome's network service parses it, from a
// response's header lines or a meta element, and holds a URL to it, which the
// library and the Page share: network::mojom::ContentSecurityPolicy, its
// parser and CSPContext, and the subsumption and Allow-CSP-From checks of CSP
// Embedded Enforcement, ported with the upstream names kept. A Page has no
// fenced frames, so nothing here checks an opaque one.
//
// Upstream: services/network/public/mojom/content_security_policy.mojom
// Upstream: services/network/public/mojom/integrity_algorithm.mojom
// Upstream: services/network/public/mojom/origin_or_wildcard_header_value.mojom
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy.h
// Upstream: services/network/public/cpp/content_security_policy/csp_context.h

#ifndef MITTO_CONTENT_SECURITY_POLICY_H_
#define MITTO_CONTENT_SECURITY_POLICY_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/span.h"
#include "mitto/dom/sandbox_flags.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/third_party/mozilla/url_parse.h"

namespace mitto::network {

enum class ContentSecurityPolicyType : uint8_t {
  kReport,
  kEnforce,
};

enum class ContentSecurityPolicySource : uint8_t {
  // From the response's header lines.
  kHTTP,
  // From a meta element whose http-equiv is Content-Security-Policy.
  kMeta,
};

struct ContentSecurityPolicyHeader {
  ContentSecurityPolicyHeader();
  ContentSecurityPolicyHeader(std::string header_value,
                              ContentSecurityPolicyType type,
                              ContentSecurityPolicySource source);
  ContentSecurityPolicyHeader(const ContentSecurityPolicyHeader&);
  ContentSecurityPolicyHeader(ContentSecurityPolicyHeader&&);
  ContentSecurityPolicyHeader& operator=(const ContentSecurityPolicyHeader&);
  ContentSecurityPolicyHeader& operator=(ContentSecurityPolicyHeader&&);
  ~ContentSecurityPolicyHeader();

  std::string header_value;
  ContentSecurityPolicyType type = ContentSecurityPolicyType::kEnforce;
  ContentSecurityPolicySource source = ContentSecurityPolicySource::kHTTP;
};

// The algorithms of a hash source, in the order whose last is the strongest.
enum class IntegrityAlgorithm : uint8_t {
  kSha256,
  kSha384,
  kSha512,
  kEd25519,
};

struct IntegrityMetadata {
  IntegrityMetadata();
  IntegrityMetadata(IntegrityAlgorithm algorithm, std::vector<uint8_t> value);
  IntegrityMetadata(const IntegrityMetadata&);
  IntegrityMetadata(IntegrityMetadata&&);
  IntegrityMetadata& operator=(const IntegrityMetadata&);
  IntegrityMetadata& operator=(IntegrityMetadata&&);
  ~IntegrityMetadata();

  auto operator<=>(const IntegrityMetadata&) const = default;
  bool operator==(const IntegrityMetadata&) const = default;

  IntegrityAlgorithm algorithm = IntegrityAlgorithm::kSha256;
  std::vector<uint8_t> value;
};

struct CSPSource {
  CSPSource();
  CSPSource(std::string scheme,
            std::string host,
            int port,
            std::string path,
            bool is_host_wildcard,
            bool is_port_wildcard);
  CSPSource(const CSPSource&);
  CSPSource(CSPSource&&);
  CSPSource& operator=(const CSPSource&);
  CSPSource& operator=(CSPSource&&);
  ~CSPSource();

  bool operator==(const CSPSource&) const = default;

  std::string scheme;
  std::string host;
  int port = url::PORT_UNSPECIFIED;
  std::string path;
  bool is_host_wildcard = false;
  bool is_port_wildcard = false;
};

struct CSPSourceList {
  CSPSourceList();
  CSPSourceList(const CSPSourceList&);
  CSPSourceList(CSPSourceList&&);
  CSPSourceList& operator=(const CSPSourceList&);
  CSPSourceList& operator=(CSPSourceList&&);
  ~CSPSourceList();

  bool operator==(const CSPSourceList&) const = default;

  std::vector<CSPSource> sources;
  std::vector<std::string> nonces;
  std::vector<IntegrityMetadata> hashes;
  // The hashes of URLs that the list allows, which Chrome 157 parses in
  // script-src too, as ScriptSrcHashesV1 is on.
  std::vector<IntegrityMetadata> url_hashes;
  // The hashes of scripts that the list lets eval() run, likewise.
  std::vector<IntegrityMetadata> eval_hashes;

  // * and 'self' are not among the sources, but flags of the list.
  bool allow_self = false;
  bool allow_star = false;
  bool allow_inline = false;
  bool allow_inline_speculation_rules = false;
  bool allow_eval = false;
  bool allow_wasm_eval = false;
  bool allow_wasm_unsafe_eval = false;
  // 'strict-dynamic'.
  bool allow_dynamic = false;
  // 'strict-dynamic-url'.
  bool allow_dynamic_url = false;
  bool allow_unsafe_hashes = false;
  bool report_sample = false;
  bool allow_trusted_types_eval = false;
  std::optional<IntegrityAlgorithm> report_hash_algorithm;
};

enum class CSPDirectiveName : uint8_t {
  kUnknown,

  kBaseURI,
  kBlockAllMixedContent,
  kChildSrc,
  kConnectSrc,
  kDefaultSrc,
  kFencedFrameSrc,
  kFontSrc,
  kFormAction,
  kFrameAncestors,
  kFrameSrc,
  kImgSrc,
  kManifestSrc,
  kMediaSrc,
  kObjectSrc,
  kReportTo,
  kReportURI,
  kRequireTrustedTypesFor,
  kSandbox,
  kScriptSrc,
  kScriptSrcV2,
  kScriptSrcAttr,
  kScriptSrcElem,
  kStyleSrc,
  kStyleSrcAttr,
  kStyleSrcElem,
  kTreatAsPublicAddress,
  kTrustedTypes,
  kUpgradeInsecureRequests,
  kWorkerSrc,
};

enum class CSPRequireTrustedTypesFor : uint8_t {
  kNone,
  kScript,
};

// The value of a trusted-types directive. A policy without the directive has
// none at all, and one with an empty list lets no policy be made.
struct CSPTrustedTypes {
  CSPTrustedTypes();
  CSPTrustedTypes(const CSPTrustedTypes&);
  CSPTrustedTypes(CSPTrustedTypes&&);
  CSPTrustedTypes& operator=(const CSPTrustedTypes&);
  CSPTrustedTypes& operator=(CSPTrustedTypes&&);
  ~CSPTrustedTypes();

  // The names of the policies it allows.
  std::vector<std::string> list;
  // *: every name.
  bool allow_any = false;
  // 'allow-duplicates': a name that a policy already has.
  bool allow_duplicates = false;
};

struct ContentSecurityPolicy {
  ContentSecurityPolicy();
  ContentSecurityPolicy(const ContentSecurityPolicy&);
  ContentSecurityPolicy(ContentSecurityPolicy&&);
  ContentSecurityPolicy& operator=(const ContentSecurityPolicy&);
  ContentSecurityPolicy& operator=(ContentSecurityPolicy&&);
  ~ContentSecurityPolicy();

  // What 'self' matches: the scheme, host and port of the URL that the policy
  // came with.
  CSPSource self_origin;
  // Each directive's value as it was written, which a report names.
  base::flat_map<CSPDirectiveName, std::string> raw_directives;
  base::flat_map<CSPDirectiveName, CSPSourceList> directives;
  bool upgrade_insecure_requests = false;
  bool treat_as_public_address = false;
  bool block_all_mixed_content = false;
  // What the sandbox directive withholds, kNone without one.
  SandboxFlags sandbox = SandboxFlags::kNone;
  ContentSecurityPolicyHeader header;
  // Whether report-to names the endpoints, rather than report-uri.
  bool use_reporting_api = false;
  std::vector<std::string> report_endpoints;
  CSPRequireTrustedTypesFor require_trusted_types_for =
      CSPRequireTrustedTypesFor::kNone;
  std::optional<CSPTrustedTypes> trusted_types;
  // What the parser found wrong, each as Chrome's console says it.
  std::vector<std::string> parsing_errors;
};

// Where the script was that a violation came from.
struct SourceLocation {
  SourceLocation();
  SourceLocation(const SourceLocation&);
  SourceLocation(SourceLocation&&);
  SourceLocation& operator=(const SourceLocation&);
  SourceLocation& operator=(SourceLocation&&);
  ~SourceLocation();

  std::string url;
  uint32_t line = 0;
  uint32_t column = 0;
};

// A violation of a policy, which a CSPContext reports.
struct CSPViolation {
  CSPViolation();
  CSPViolation(const CSPViolation&);
  CSPViolation(CSPViolation&&);
  CSPViolation& operator=(const CSPViolation&);
  CSPViolation& operator=(CSPViolation&&);
  ~CSPViolation();

  // The directive of the policy that blocked it, which may be the fallback of
  // the effective one.
  std::string directive;
  // The directive that the check asked for.
  std::string effective_directive;
  // What the console says of it.
  std::string console_message;
  GURL blocked_url;
  std::vector<std::string> report_endpoints;
  bool use_reporting_api = false;
  // The policy's header value.
  std::string header;
  ContentSecurityPolicyType type = ContentSecurityPolicyType::kEnforce;
  SourceLocation source_location;
};

// Whether a check allows, and whether it would if * did not match ws: and
// wss:, which Chrome only counts.
class CSPCheckResult {
 public:
  explicit CSPCheckResult(bool);

  CSPCheckResult& operator&=(const CSPCheckResult&);

  bool operator==(const CSPCheckResult&) const;

  explicit operator bool() const;

  static CSPCheckResult Allowed();
  static CSPCheckResult Blocked();
  static CSPCheckResult AllowedOnlyIfWildcardMatchesWs();

  bool WouldBlockIfWildcardDoesNotMatchWs() const;

  bool IsAllowed() const;

 private:
  CSPCheckResult(bool allowed, bool allowed_if_wildcard_does_not_match_ws);

  bool allowed_;
  bool allowed_if_wildcard_does_not_match_ws_;
};

// The document or worker whose policies a URL is held to, which says how to
// report a violation and which schemes no policy holds.
class CSPContext {
 public:
  // Which policies IsAllowedByCsp() checks.
  enum class CheckCSPDisposition {
    // The report-only ones.
    kCheckReportOnlyCsp,
    // The enforced ones, which still report.
    kCheckEnforcedCsp,
    kCheckAllCsp,
  };

  CSPContext();
  virtual ~CSPContext();

  // Whether `policies` allow `url` for `directive_name`, reporting each
  // violation to ReportContentSecurityPolicyViolation().
  CSPCheckResult IsAllowedByCsp(
      const std::vector<ContentSecurityPolicy>& policies,
      CSPDirectiveName directive_name,
      const GURL& url,
      const GURL& url_before_redirects,
      bool has_followed_redirect,
      const SourceLocation& source_location,
      CheckCSPDisposition check_csp_disposition);

  // Called for each violation that IsAllowedByCsp() finds.
  virtual void ReportContentSecurityPolicyViolation(CSPViolation violation);

  // Hides what a violation may not tell another origin.
  virtual void SanitizeDataForUseInCspViolation(
      CSPDirectiveName directive,
      GURL* blocked_url,
      SourceLocation* source_location) const;

  virtual bool SchemeShouldBypassCSP(std::string_view scheme);
};

// The next directive after `directive` in the fallback list of
// `original_directive`, or kUnknown at its end.
CSPDirectiveName CSPFallbackDirective(CSPDirectiveName directive,
                                      CSPDirectiveName original_directive);

// The values of the Content-Security-Policy and then the
// Content-Security-Policy-Report-Only lines among `lines`, header lines each
// ended by CRLF or LF, each with the type of its policies.
std::vector<std::pair<std::string_view, ContentSecurityPolicyType>>
ContentSecurityPolicyHeaderValues(std::string_view lines);

// Appends the policies of the Content-Security-Policy and then the
// Content-Security-Policy-Report-Only lines among `lines`, resolving
// report-uri against `base_url`, which is also the URL whose origin 'self'
// matches.
void AddContentSecurityPolicyFromHeaders(
    std::string_view lines,
    const GURL& base_url,
    std::vector<ContentSecurityPolicy>& out);

// The policies of one header value, a policy for each part between commas.
std::vector<ContentSecurityPolicy> ParseContentSecurityPolicies(
    std::string_view header,
    ContentSecurityPolicyType type,
    ContentSecurityPolicySource source,
    const GURL& base_url);

// Parses a source expression into `csp_source`. Returns false on an error,
// and may add a parsing error even when it returns true, for a path with a
// query or a fragment.
bool ParseSource(CSPDirectiveName directive_name,
                 std::string_view expression,
                 CSPSource* csp_source,
                 std::vector<std::string>& parsing_errors);

// Parses a directive's source list.
CSPSourceList ParseSourceList(CSPDirectiveName directive_name,
                              std::string_view directive_value,
                              std::vector<std::string>& parsing_errors);

// Whether `policy` allows `url` for `directive_name`, reporting a violation
// to `context`. A report-only policy allows what it reports.
CSPCheckResult CheckContentSecurityPolicy(
    const ContentSecurityPolicy& policy,
    CSPDirectiveName directive_name,
    const GURL& url,
    const GURL& url_before_redirects,
    bool has_followed_redirect,
    CSPContext* context,
    const SourceLocation& source_location);

// Whether one of `policies` has upgrade-insecure-requests.
bool ShouldUpgradeInsecureRequest(
    const std::vector<ContentSecurityPolicy>& policies);

// Whether one of `policies` has treat-as-public-address.
bool ShouldTreatAsPublicAddress(
    const std::vector<ContentSecurityPolicy>& policies);

// Gives an http: URL that is not potentially trustworthy the https: scheme,
// and port 443 for 80.
void UpgradeInsecureRequest(GURL* url);

// The value of a response's Allow-CSP-From: *, an origin, or the console's
// words for one that is neither.
struct OriginOrWildcardHeaderValue {
  enum class Tag : uint8_t {
    kAllowStar,
    kOrigin,
    kErrorMessage,
  };

  OriginOrWildcardHeaderValue();
  OriginOrWildcardHeaderValue(const OriginOrWildcardHeaderValue&);
  OriginOrWildcardHeaderValue(OriginOrWildcardHeaderValue&&);
  OriginOrWildcardHeaderValue& operator=(const OriginOrWildcardHeaderValue&);
  OriginOrWildcardHeaderValue& operator=(OriginOrWildcardHeaderValue&&);
  ~OriginOrWildcardHeaderValue();

  static OriginOrWildcardHeaderValue NewAllowStar();
  static OriginOrWildcardHeaderValue NewOrigin(url::Origin origin);
  static OriginOrWildcardHeaderValue NewErrorMessage(std::string message);

  bool is_allow_star() const { return tag == Tag::kAllowStar; }
  bool is_origin() const { return tag == Tag::kOrigin; }
  bool is_error_message() const { return tag == Tag::kErrorMessage; }

  Tag tag = Tag::kAllowStar;
  // kOrigin's.
  url::Origin origin;
  // kErrorMessage's.
  std::string error_message;
};

// The Allow-CSP-From of a response, from its value as
// HttpResponseHeaders::GetNormalizedHeader() joins its lines, or nullopt for
// none.
std::optional<OriginOrWildcardHeaderValue> ParseAllowCSPFromHeader(
    const std::optional<std::string>& allow_csp_from);

// Whether `policy`, an iframe's csp attribute as one policy, or nullopt for
// none, may be what its frame's documents are required to enforce: it has no
// report-uri or report-to, and `context`, the parent document's required
// policy if it has one, subsumes it. Says why not in `error_message`.
// https://w3c.github.io/webappsec-cspee/#iframe-csp-valid-attribute-value
bool IsValidRequiredCSPAttr(const std::optional<ContentSecurityPolicy>& policy,
                            const ContentSecurityPolicy* context,
                            std::string& error_message);

// Whether `policy_a` subsumes the list `policies_b`, all of whose policies
// have the same self_origin.
// https://w3c.github.io/webappsec-cspee/#subsume-policy-list
bool Subsumes(const ContentSecurityPolicy& policy_a,
              base::span<const ContentSecurityPolicy> policies_b);

// Whether `allow_csp_from`, which may be null, allows `request_origin`.
bool AllowCspFromAllowOrigin(const url::Origin& request_origin,
                             const OriginOrWildcardHeaderValue* allow_csp_from);

// Whether the response at `response_url` lets its embedder, of
// `request_origin`, enforce any policy on it: a local scheme's, or one whose
// `allow_csp_from` allows the embedder. Gives `required_csp` the self_origin
// that it then has.
// https://w3c.github.io/webappsec-cspee/#origin-allowed
bool AllowsBlanketEnforcementOfRequiredCSP(
    const url::Origin& request_origin,
    const GURL& response_url,
    const OriginOrWildcardHeaderValue* allow_csp_from,
    ContentSecurityPolicy& required_csp);

std::string ToString(CSPDirectiveName name);

}  // namespace mitto::network

#endif  // MITTO_CONTENT_SECURITY_POLICY_H_
