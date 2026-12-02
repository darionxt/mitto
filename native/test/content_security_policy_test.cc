// Copyright 2020 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Runs the cases of the network service's Content-Security-Policy tests
// against the parser and the matching in native/, which the library and the
// Page share:
//
//   content_security_policy_test
//
// It prints each check that fails, with what it expected and what it got, and
// exits with an error if any does. The cases are the upstream tests', as the
// Engine Release has them, with Chrome 157's features: CSPScriptSrcV2 off, so
// script-src-v2 is not a directive, and ScriptSrcHashesV1 on. Left out: the
// subsumption and intersection tests and the required CSP attribute's, which
// belong to CSP Embedded Enforcement, and those of opaque fenced frames, which
// a Page does not have.
//
// Upstream: services/network/public/cpp/content_security_policy/content_security_policy_unittest.cc
// Upstream: services/network/public/cpp/content_security_policy/csp_source_unittest.cc
// Upstream: services/network/public/cpp/content_security_policy/csp_source_list_unittest.cc
// Upstream: services/network/public/cpp/content_security_policy/csp_context_unittest.cc

#include "mitto/content_security_policy.h"

#include <stdint.h>
#include <stdio.h>

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/csp_source.h"
#include "mitto/csp_source_list.h"
#include "mitto/dom/sandbox_flags.h"
#include "url/gurl.h"

namespace mitto::network {
namespace {

int g_checks = 0;
int g_failures = 0;

// What the checks that run now are of.
std::string& TraceText() {
  static base::NoDestructor<std::string> trace;
  return *trace;
}

void Report(const std::string& message) {
  fprintf(stdout, "%s", message.c_str());
}

void Check(bool passed, std::string_view what) {
  ++g_checks;
  if (!passed) {
    ++g_failures;
    Report(base::StrCat({"FAIL ", TraceText(), ": ", what, "\n"}));
  }
}

void CheckEq(std::string_view got,
             std::string_view expected,
             std::string_view what) {
  Check(got == expected, base::StrCat({what, "\n  expected: ", expected,
                                       "\n  got:      ", got}));
}

void CheckEq(size_t got, size_t expected, std::string_view what) {
  Check(got == expected,
        base::StrCat({what, ": expected ", base::NumberToString(expected),
                      ", got ", base::NumberToString(got)}));
}

// The trace of the checks of a test case, as SCOPED_TRACE gives one.
class Trace {
 public:
  explicit Trace(std::string_view name) : old_(std::move(TraceText())) {
    TraceText() = base::StrCat({old_, old_.empty() ? "" : " / ", name});
  }
  ~Trace() { TraceText() = std::move(old_); }

 private:
  std::string old_;
};

std::string HeaderLine(std::string_view name, std::string_view value) {
  return base::StrCat({name, ": ", value, "\r\n"});
}

std::vector<ContentSecurityPolicy> ParseLines(std::string_view lines,
                                              const GURL& url) {
  std::vector<ContentSecurityPolicy> policies;
  AddContentSecurityPolicyFromHeaders(lines, url, policies);
  return policies;
}

std::vector<ContentSecurityPolicy> ParseCSP(std::string_view expression) {
  return ParseLines(HeaderLine("Content-Security-Policy", expression),
                    GURL("https://example.com/"));
}

ContentSecurityPolicy ParseOneCspReportOnly(std::string_view expression) {
  std::vector<ContentSecurityPolicy> policies =
      ParseLines(HeaderLine("Content-Security-Policy-Report-Only", expression),
                 GURL("https://example.com/"));
  CHECK_EQ(policies.size(), 1u);
  return std::move(policies[0]);
}

std::vector<ContentSecurityPolicy> ParseMeta(std::string_view header) {
  return ParseContentSecurityPolicies(
      header, ContentSecurityPolicyType::kEnforce,
      ContentSecurityPolicySource::kMeta, GURL("https://www.example.org"));
}

const CSPSourceList& Directive(const ContentSecurityPolicy& policy,
                               CSPDirectiveName name) {
  static const base::NoDestructor<CSPSourceList> none;
  const auto it = policy.directives.find(name);
  return it == policy.directives.end() ? *none : it->second;
}

std::string RawDirective(const ContentSecurityPolicy& policy,
                         CSPDirectiveName name) {
  const auto it = policy.raw_directives.find(name);
  return it == policy.raw_directives.end() ? "(none)" : it->second;
}

std::string Describe(const CSPSource& source) {
  return base::StrCat({"{", source.scheme, ",", source.host, ",",
                       base::NumberToString(source.port), ",", source.path, ",",
                       source.is_host_wildcard ? "true" : "false", ",",
                       source.is_port_wildcard ? "true" : "false", "}"});
}

void CheckSource(const CSPSource& got, const CSPSource& expected) {
  Check(got == expected, base::StrCat({"source: expected ", Describe(expected),
                                       ", got ", Describe(got)}));
}

class CSPContextTest : public CSPContext {
 public:
  const std::vector<CSPViolation>& violations() const { return violations_; }

  void AddSchemeToBypassCSP(const std::string& scheme) {
    scheme_to_bypass_.insert(scheme);
  }

  bool SchemeShouldBypassCSP(std::string_view scheme) override {
    return scheme_to_bypass_.contains(std::string(scheme));
  }

  void ClearViolations() { violations_.clear(); }

  void set_sanitize_data_for_use_in_csp_violation(bool value) {
    sanitize_data_for_use_in_csp_violation_ = value;
  }

  void SanitizeDataForUseInCspViolation(
      CSPDirectiveName directive,
      GURL* blocked_url,
      SourceLocation* source_location) const override {
    if (!sanitize_data_for_use_in_csp_violation_) {
      return;
    }
    *blocked_url = blocked_url->DeprecatedGetOriginAsURL();
    source_location->url =
        GURL(source_location->url).DeprecatedGetOriginAsURL().spec();
    source_location->line = 0u;
    source_location->column = 0u;
  }

 private:
  void ReportContentSecurityPolicyViolation(CSPViolation violation) override {
    violations_.push_back(std::move(violation));
  }

  std::vector<CSPViolation> violations_;
  std::set<std::string> scheme_to_bypass_;
  bool sanitize_data_for_use_in_csp_violation_ = false;
};

ContentSecurityPolicy EmptyCSP() {
  ContentSecurityPolicy policy;
  policy.self_origin =
      CSPSource("", "", url::PORT_UNSPECIFIED, "", false, false);
  return policy;
}

CSPSource BuildCSPSource(const char* scheme, const char* host) {
  return CSPSource(scheme, host, url::PORT_UNSPECIFIED, "", false, false);
}

// A policy of one directive and no report endpoints.
ContentSecurityPolicy BuildPolicy(
    CSPDirectiveName directive_name,
    std::vector<CSPSource> sources,
    CSPSource self_source =
        CSPSource("", "", url::PORT_UNSPECIFIED, "", false, false)) {
  CSPSourceList source_list;
  source_list.sources = std::move(sources);
  ContentSecurityPolicy policy = EmptyCSP();
  policy.directives[directive_name] = std::move(source_list);
  policy.self_origin = std::move(self_source);
  return policy;
}

ContentSecurityPolicy DefaultSrc(const char* scheme, const char* host) {
  return BuildPolicy(CSPDirectiveName::kDefaultSrc,
                     {BuildCSPSource(scheme, host)});
}

bool Allows(const ContentSecurityPolicy& policy,
            CSPDirectiveName directive,
            const GURL& url,
            CSPContextTest& context,
            const GURL& url_before_redirects = GURL()) {
  return CheckContentSecurityPolicy(policy, directive, url,
                                    url_before_redirects, false, &context,
                                    SourceLocation())
      .IsAllowed();
}

// content_security_policy_unittest.cc

struct ExpectedResult {
  std::vector<CSPSource> parsed_sources;
  bool allow_self = false;
  bool allow_star = false;
};

CSPSource Host(const char* scheme,
               const char* host,
               int port = url::PORT_UNSPECIFIED,
               const char* path = "",
               bool is_host_wildcard = false,
               bool is_port_wildcard = false) {
  return CSPSource(scheme, host, port, path, is_host_wildcard,
                   is_port_wildcard);
}

void ParseFrameAncestors() {
  Trace trace("ParseFrameAncestors");
  const std::pair<const char*, ExpectedResult> test_data[] = {
      // Scheme.
      {":", {}},
      {"a:", {{Host("a", "")}}},
      {"1ba:", {}},
      {"-:", {}},
      {"abcd:", {{Host("abcd", "")}}},
      {"a123:", {{Host("a123", "")}}},
      {"a+-:", {{Host("a+-", "")}}},
      {"a1+-:", {{Host("a1+-", "")}}},
      {"wrong_scheme", {}},
      {"wrong_scheme://", {}},
      // Host.
      {"*.", {}},
      {"*.a", {{Host("", "a", url::PORT_UNSPECIFIED, "", true, false)}}},
      {"a.*", {}},
      {"a.*.b", {}},
      {"*a", {}},
      {"a", {{Host("", "a")}}},
      {"a.b.c", {{Host("", "a.b.c")}}},
      {".b.c", {}},
      {"a..c", {}},
      {"a.", {{Host("", "a.")}}},
      {"a.b.", {{Host("", "a.b.")}}},
      {"az09-", {{Host("", "az09-")}}},
      {"+", {}},
      {"---.com", {{Host("", "---.com")}}},
      // Port.
      {"scheme://host:", {}},
      {"a:80", {{Host("", "a", 80)}}},
      {"a:*", {{Host("", "a", url::PORT_UNSPECIFIED, "", false, true)}}},
      {"a:000", {{Host("", "a", 0)}}},
      {"a:0", {{Host("", "a", 0)}}},
      {"a:-1", {}},
      {"a:+1", {}},
      // Path.
      {"example.com/%48%65%6c%6c%6f%20%57%6f%72%6c%64",
       {{Host("", "example.com", url::PORT_UNSPECIFIED, "/Hello World")}}},
      // Keywords.
      {"'none'", {{}, false, false}},
      {"'self'", {{}, true, false}},
      {"*", {{}, false, true}},
      // An invalid 'none' is ignored.
      {"example.com 'none'", {{Host("", "example.com")}}},
      // Other.
      {"*:*", {{Host("", "", url::PORT_UNSPECIFIED, "", true, true)}}},
      {"http:", {{Host("http", "")}}},
      {"https://*", {{Host("https", "", url::PORT_UNSPECIFIED, "", true)}}},
      {"http:/example.com", {}},
      {"http://", {}},
      {"example.com", {{Host("", "example.com")}}},
      {"example.com/path",
       {{Host("", "example.com", url::PORT_UNSPECIFIED, "/path")}}},
      {"https://example.com", {{Host("https", "example.com")}}},
      {"https://example.com/path",
       {{Host("https", "example.com", url::PORT_UNSPECIFIED, "/path")}}},
      {"https://example.com:1234", {{Host("https", "example.com", 1234)}}},
      {"https://example.com:2345/some/path",
       {{Host("https", "example.com", 2345, "/some/path")}}},
      {"example.com example.org",
       {{Host("", "example.com"), Host("", "example.org")}}},
      {"example.com\texample.org",
       {{Host("", "example.com"), Host("", "example.org")}}},
      {"about:blank", {}},
      {"", {}},
  };
  for (const auto& [header, expected] : test_data) {
    Trace case_trace(header);
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP(base::StrCat({"frame-ancestors ", header}));
    const CSPSourceList& frame_ancestors =
        Directive(policies[0], CSPDirectiveName::kFrameAncestors);
    CheckEq(frame_ancestors.sources.size(), expected.parsed_sources.size(),
            "sources");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
            header, "raw directive");
    for (size_t i = 0; i < std::min(frame_ancestors.sources.size(),
                                    expected.parsed_sources.size());
         ++i) {
      CheckSource(frame_ancestors.sources[i], expected.parsed_sources[i]);
    }
    Check(frame_ancestors.allow_self == expected.allow_self, "allow_self");
    Check(frame_ancestors.allow_star == expected.allow_star, "allow_star");
  }
}

void ParseDirectives() {
  Trace trace("ParseDirectives");
  {
    Trace case_trace("case-insensitive names");
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("ScrIPT-sRc 'none'; img-src 'none'");
    CheckEq(policies[0].directives.size(), 2u, "directives");
    CheckEq(policies[0].raw_directives.size(), 2u, "raw directives");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kScriptSrc), "'none'",
            "script-src");
    const CSPSourceList& script_src =
        Directive(policies[0], CSPDirectiveName::kScriptSrc);
    Check(script_src.sources.empty() && !script_src.allow_self &&
              !script_src.allow_star,
          "script-src is 'none'");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kImgSrc), "'none'",
            "img-src");
    CheckEq(policies[0].parsing_errors.size(), 0u, "errors");
  }
  {
    Trace case_trace("one duplicate directive");
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(
        "frame-ancestors example.com; script-src example2.com; "
        "frame-ancestors example3.com");
    CheckEq(policies[0].directives.size(), 2u, "directives");
    CheckEq(policies[0].raw_directives.size(), 2u, "raw directives");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
            "example.com", "frame-ancestors");
    const CSPSourceList& frame_ancestors =
        Directive(policies[0], CSPDirectiveName::kFrameAncestors);
    CheckEq(frame_ancestors.sources.size(), 1u, "frame-ancestors sources");
    if (!frame_ancestors.sources.empty()) {
      CheckSource(frame_ancestors.sources[0], Host("", "example.com"));
    }
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kScriptSrc),
            "example2.com", "script-src");
    const CSPSourceList& script_src =
        Directive(policies[0], CSPDirectiveName::kScriptSrc);
    CheckEq(script_src.sources.size(), 1u, "script-src sources");
    if (!script_src.sources.empty()) {
      CheckSource(script_src.sources[0], Host("", "example2.com"));
    }
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "Ignoring duplicate Content-Security-Policy directive "
              "'frame-ancestors'.",
              "error");
    }
  }
  {
    Trace case_trace("one invalid directive");
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("other-directive value; frame-ancestors example.org");
    CheckEq(policies[0].directives.size(), 1u, "directives");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
            "example.org", "frame-ancestors");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(
          policies[0].parsing_errors[0],
          "Unrecognized Content-Security-Policy directive 'other-directive'.",
          "error");
    }
  }
  {
    Trace case_trace("invalid characters in a name");
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("frame_ancestors example.com;");
    Check(policies[0].directives.empty(), "no directives");
    Check(policies[0].raw_directives.empty(), "no raw directives");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "The Content-Security-Policy directive name 'frame_ancestors' "
              "contains one or more invalid characters. Only ASCII "
              "alphanumeric characters or dashes '-' are allowed in directive "
              "names.",
              "error");
    }
  }
  {
    Trace case_trace("invalid characters in a value");
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("frame-ancestors \xC3\xBC.com;");
    Check(policies[0].directives.empty(), "no directives");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "The value for the Content-Security-Policy directive "
              "'frame-ancestors' contains one or more invalid characters. In "
              "a source expression, non-whitespace characters outside ASCII "
              "0x21-0x7E must be Punycode-encoded, as described in RFC 3492 "
              "(https://tools.ietf.org/html/rfc3492), if part of the hostname "
              "and percent-encoded, as described in RFC 3986, section 2.1 "
              "(http://tools.ietf.org/html/rfc3986#section-2.1), if part of "
              "the path.",
              "error");
    }
  }
  {
    Trace case_trace("missing semicolon");
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("frame-ancestors object-src");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
            "object-src", "frame-ancestors");
    const CSPSourceList& frame_ancestors =
        Directive(policies[0], CSPDirectiveName::kFrameAncestors);
    CheckEq(frame_ancestors.sources.size(), 1u, "sources");
    if (!frame_ancestors.sources.empty()) {
      CheckSource(frame_ancestors.sources[0], Host("", "object-src"));
    }
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "The Content-Security-Policy directive 'frame-ancestors' "
              "contains 'object-src' as a source expression. Did you want to "
              "add it as a directive and forget a semicolon?",
              "error");
    }
  }
  for (const auto& [header, raw, error] :
       {std::tuple<const char*, const char*, const char*>{
            "frame-ancestors http://example.org/index.html?a=b;",
            "http://example.org/index.html?a=b",
            "The source list for Content Security Policy directive "
            "'frame-ancestors' contains a source with an invalid path: "
            "'/index.html?a=b'. The query component, including the '?', will "
            "be ignored."},
        {"frame-ancestors http://example.org/index.html#a;",
         "http://example.org/index.html#a",
         "The source list for Content Security Policy directive "
         "'frame-ancestors' contains a source with an invalid path: "
         "'/index.html#a'. The fragment identifier, including the '#', will be "
         "ignored."}}) {
    Trace case_trace(header);
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(header);
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors), raw,
            "frame-ancestors");
    const CSPSourceList& frame_ancestors =
        Directive(policies[0], CSPDirectiveName::kFrameAncestors);
    CheckEq(frame_ancestors.sources.size(), 1u, "sources");
    if (!frame_ancestors.sources.empty()) {
      CheckSource(
          frame_ancestors.sources[0],
          Host("http", "example.org", url::PORT_UNSPECIFIED, "/index.html"));
    }
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0], error, "error");
    }
  }
  {
    Trace case_trace("two header lines");
    const std::vector<ContentSecurityPolicy> policies =
        ParseLines(base::StrCat({HeaderLine("Content-Security-Policy",
                                            "frame-ancestors example.com"),
                                 HeaderLine("Content-Security-Policy",
                                            "frame-ancestors example.org")}),
                   GURL("https://example.com/"));
    CheckEq(policies.size(), 2u, "policies");
    if (policies.size() == 2) {
      CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
              "example.com", "first");
      CheckEq(RawDirective(policies[1], CSPDirectiveName::kFrameAncestors),
              "example.org", "second");
    }
  }
  {
    // A Page's header lines end with LF alone.
    Trace case_trace("header lines ended by LF");
    const std::vector<ContentSecurityPolicy> policies = ParseLines(
        "Content-Security-Policy-Report-Only: frame-ancestors example.org\n"
        "Content-Security-Policy: frame-ancestors example.com\n",
        GURL("https://example.com/"));
    CheckEq(policies.size(), 2u, "policies");
    if (policies.size() == 2) {
      CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
              "example.com", "enforced first");
      Check(policies[0].header.type == ContentSecurityPolicyType::kEnforce,
            "enforced");
      CheckEq(RawDirective(policies[1], CSPDirectiveName::kFrameAncestors),
              "example.org", "report-only second");
      Check(policies[1].header.type == ContentSecurityPolicyType::kReport,
            "report-only");
    }
  }
  {
    Trace case_trace("policies between commas");
    std::vector<ContentSecurityPolicy> policies =
        ParseCSP("other-directive value, frame-ancestors example.org");
    CheckEq(policies.size(), 2u, "policies");
    if (policies.size() == 2) {
      CheckEq(RawDirective(policies[1], CSPDirectiveName::kFrameAncestors),
              "example.org", "second");
    }
    policies = ParseCSP(
        "frame-ancestors example.com, frame-ancestors "
        "example.org");
    CheckEq(policies.size(), 2u, "policies of frame-ancestors");
    if (policies.size() == 2) {
      CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
              "example.com", "first");
      CheckEq(RawDirective(policies[1], CSPDirectiveName::kFrameAncestors),
              "example.org", "second");
    }
  }
  {
    Trace case_trace("frame-ancestors and report-to");
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(
        "report-to http://example.com/report; frame-ancestors example.com");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kFrameAncestors),
            "example.com", "frame-ancestors");
    CheckEq(policies[0].report_endpoints.size(), 1u, "endpoints");
    if (!policies[0].report_endpoints.empty()) {
      CheckEq(policies[0].report_endpoints[0], "http://example.com/report",
              "endpoint");
    }
    Check(policies[0].use_reporting_api, "use_reporting_api");
  }
}

void VerticalTabIsNotAsciiWhitespace() {
  Trace trace("VerticalTabIsNotAsciiWhitespace");
  const auto parse = [](std::string_view header) {
    return ParseContentSecurityPolicies(
        header, ContentSecurityPolicyType::kEnforce,
        ContentSecurityPolicySource::kHTTP, GURL("https://example.com/"));
  };
  for (const char* header :
       {"default-src\v'self'", "default-src 'self'\v'unsafe-inline'",
        "script-src 'none';\vdefault-src 'self'"}) {
    Trace case_trace(header);
    const std::vector<ContentSecurityPolicy> policies = parse(header);
    CheckEq(policies.size(), 1u, "policies");
    Check(!policies[0].directives.contains(CSPDirectiveName::kDefaultSrc),
          "no default-src");
  }
  const std::vector<ContentSecurityPolicy> policies =
      parse("default-src 'none',\vdefault-src 'self'");
  CheckEq(policies.size(), 2u, "policies");
  if (policies.size() == 2) {
    Check(policies[0].directives.contains(CSPDirectiveName::kDefaultSrc),
          "first has default-src");
    Check(!policies[1].directives.contains(CSPDirectiveName::kDefaultSrc),
          "second has none");
  }
}

void ParseRemovedDirectives() {
  Trace trace("ParseAllow, ParseOptions, ParsePolicyUri, ParsePluginTypes");
  const std::pair<const char*, const char*> cases[] = {
      {"allow    'none'",
       "The 'allow' directive has been replaced with 'default-src'. Please use "
       "that directive instead, as 'allow' has no effect."},
      {"options 'unsafe-inline'",
       "The 'options' directive has been replaced with the 'unsafe-inline' and "
       "'unsafe-eval' source expressions for the 'script-src' and 'style-src' "
       "directives. Please use those directives instead, as 'options' has no "
       "effect."},
      {"policy-uri   https://example.com/my-csp",
       "The 'policy-uri' directive has been removed from the specification. "
       "Please specify a complete policy via the Content-Security-Policy "
       "header."},
      {"plugin-types    application/pdf text/plain",
       "The Content-Security-Policy directive 'plugin-types' has been removed "
       "from the specification. If you want to block plugins, consider "
       "specifying \"object-src 'none'\" instead."},
  };
  for (const auto& [header, error] : cases) {
    Trace case_trace(header);
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(header);
    CheckEq(policies[0].directives.size(), 0u, "directives");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0], error, "error");
    }
  }
}

void ParseRequireTrustedTypesFor() {
  Trace trace("ParseRequireTrustedTypesFor");
  const struct {
    const char* input;
    size_t errors;
    CSPRequireTrustedTypesFor expected;
  } cases[] = {
      {"", 1u, CSPRequireTrustedTypesFor::kNone},
      {"'script'", 0u, CSPRequireTrustedTypesFor::kScript},
      {"'wasm' 'script'", 1u, CSPRequireTrustedTypesFor::kScript},
      {"'script' 'wasm' 'script'", 1u, CSPRequireTrustedTypesFor::kScript},
      {"'wasm'", 2u, CSPRequireTrustedTypesFor::kNone},
  };
  for (const auto& test_case : cases) {
    Trace case_trace(test_case.input);
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP(base::StrCat({"require-trusted-types-for ", test_case.input}));
    CheckEq(
        RawDirective(policies[0], CSPDirectiveName::kRequireTrustedTypesFor),
        test_case.input, "raw directive");
    CheckEq(policies[0].directives.size(), 0u, "directives");
    CheckEq(policies[0].parsing_errors.size(), test_case.errors, "errors");
    Check(policies[0].require_trusted_types_for == test_case.expected, "value");
  }
  // What the console says, with absl's empty string for no hint.
  const std::vector<ContentSecurityPolicy> policies =
      ParseCSP("require-trusted-types-for 'wasm' script");
  CheckEq(policies[0].parsing_errors.size(), 3u, "messages");
  if (policies[0].parsing_errors.size() == 3) {
    CheckEq(policies[0].parsing_errors[0],
            "Invalid expression in 'require-trusted-types-for' Content "
            "Security Policy directive: 'wasm'.\n",
            "no hint");
    CheckEq(policies[0].parsing_errors[1],
            "Invalid expression in 'require-trusted-types-for' Content "
            "Security Policy directive: script. Did you mean 'script'?\n",
            "hint");
    CheckEq(policies[0].parsing_errors[2],
            "'require-trusted-types-for' Content Security Policy directive is "
            "empty; The directive has no effect.\n",
            "empty");
  }
}

void ParseTrustedTypes() {
  Trace trace("ParseTrustedTypes");
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("script-src 'none'");
    CheckEq(policies[0].directives.size(), 1u, "directives");
    Check(!policies[0].trusted_types, "no trusted-types");
  }
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("trusted-types 'none'");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kTrustedTypes),
            "'none'", "raw");
    CheckEq(policies[0].directives.size(), 0u, "directives");
    Check(policies[0].trusted_types &&
              policies[0].trusted_types->list.empty() &&
              !policies[0].trusted_types->allow_any &&
              !policies[0].trusted_types->allow_duplicates,
          "'none'");
    CheckEq(policies[0].parsing_errors.size(), 0u, "errors");
  }
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("trusted-types policy   'none'  other_policy@ invalid~policy");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kTrustedTypes),
            "policy   'none'  other_policy@ invalid~policy", "raw");
    Check(policies[0].trusted_types.has_value(), "trusted-types");
    if (policies[0].trusted_types) {
      CheckEq(base::JoinString(policies[0].trusted_types->list, ","),
              "policy,other_policy@", "list");
      Check(!policies[0].trusted_types->allow_any, "allow_any");
      Check(!policies[0].trusted_types->allow_duplicates, "allow_duplicates");
    }
    CheckEq(policies[0].parsing_errors.size(), 2u, "errors");
    if (policies[0].parsing_errors.size() == 2) {
      CheckEq(policies[0].parsing_errors[0],
              "The value of the Content Security Policy directive "
              "'trusted_types' contains an invalid policy: 'none'. It will be "
              "ignored. Note that 'none' has no effect unless it is the only "
              "expression in the directive value.",
              "error 0");
      CheckEq(policies[0].parsing_errors[1],
              "The value of the Content Security Policy directive "
              "'trusted_types' contains an invalid policy: 'invalid~policy'. "
              "It will be ignored.",
              "error 1");
    }
  }
}

void ParseBlockAllMixedContent() {
  Trace trace("ParseBlockAllMixedContent");
  Check(!ParseCSP("script-src 'none'")[0].block_all_mixed_content, "without");
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("block-all-mixed-content");
    Check(policies[0].block_all_mixed_content, "with");
    CheckEq(policies[0].parsing_errors.size(), 0u, "errors");
  }
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("block-all-mixed-content true");
    Check(policies[0].block_all_mixed_content, "with a value");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "The Content Security Policy directive 'block-all-mixed-content' "
              "should be empty, but was delivered with a value of 'true'. The "
              "directive has been applied, and the value ignored.",
              "error");
    }
  }
}

void ParseReportEndpoint() {
  Trace trace("ParseReportEndpoint");
  const auto endpoints = [](const ContentSecurityPolicy& policy) {
    return base::JoinString(policy.report_endpoints, " ");
  };
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseLines(HeaderLine("Content-Security-Policy", "report-uri report"),
                   GURL("http://example.com/"));
    CheckEq(endpoints(policies[0]), "http://example.com/report", "report-uri");
    Check(!policies[0].use_reporting_api, "use_reporting_api");
  }
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("report-uri http://example.com/report");
    CheckEq(endpoints(policies[0]), "", "mixed content");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "The Content Security Policy directive 'report-uri' specifies as "
              "endpoint 'http://example.com/report'. This endpoint will be "
              "ignored since it violates the policy for Mixed Content.",
              "error");
    }
  }
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("report-to group");
    CheckEq(endpoints(policies[0]), "group", "report-to");
    Check(policies[0].use_reporting_api, "use_reporting_api");
  }
  {
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP("report-to group1 group2 group3");
    CheckEq(endpoints(policies[0]), "group1", "first group");
    CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "The Content Security Policy directive 'report-to' contains more "
              "than one endpoint. Only the first one will be used, the other "
              "ones will be ignored.",
              "error");
    }
  }
  {
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(
        "report-uri http://example.com/report1; report-uri "
        "http://example.com/report2; report-to "
        "http://example.com/report3");
    CheckEq(endpoints(policies[0]), "http://example.com/report3",
            "report-to wins");
    Check(policies[0].use_reporting_api, "use_reporting_api");
  }
  {
    const std::vector<ContentSecurityPolicy> policies = ParseLines(
        base::StrCat({HeaderLine("Content-Security-Policy",
                                 "report-to http://example.com/report1"),
                      HeaderLine("Content-Security-Policy",
                                 "report-uri http://example.com/report2")}),
        GURL("http://example.com/"));
    CheckEq(endpoints(policies[0]), "http://example.com/report1", "two lines");
    Check(policies[0].use_reporting_api, "use_reporting_api");
  }
}

void ParseStoresSelfOrigin() {
  Trace trace("ParseStoresSelfOrigin");
  const std::pair<const char*, CSPSource> cases[] = {
      {"https://example.com",
       CSPSource("https", "example.com", 443, "", false, false)},
      {"http://example.com/main/index.html",
       CSPSource("http", "example.com", 80, "", false, false)},
      {"file://localhost/var/www/index.html",
       CSPSource("file", "", url::PORT_UNSPECIFIED, "", false, false)},
  };
  for (const auto& [url, self_origin] : cases) {
    Trace case_trace(url);
    const std::vector<ContentSecurityPolicy> policies = ParseLines(
        HeaderLine("Content-Security-Policy", "default-src 'none'"), GURL(url));
    CheckSource(policies[0].self_origin, self_origin);
  }
}

void UpgradeInsecureRequests() {
  Trace trace("ShouldUpgradeInsecureRequest, UpgradeInsecureRequests");
  std::vector<ContentSecurityPolicy> policies;
  Check(!ShouldUpgradeInsecureRequest(policies), "no policy");
  policies.emplace_back();
  policies[0].upgrade_insecure_requests = true;
  Check(ShouldUpgradeInsecureRequest(policies), "a policy with it");

  const std::pair<const char*, const char*> cases[] = {
      {"http://example.com", "https://example.com"},
      {"http://example.com:80", "https://example.com:443"},
      {"http://example.com:8088", "https://example.com:8088"},
      {"http://127.0.0.1", "http://127.0.0.1"},
      {"http://127.0.0.8", "http://127.0.0.8"},
      {"http://localhost", "http://localhost"},
      {"http://sub.localhost", "http://sub.localhost"},
      {"https://example.com", "https://example.com"},
      {"data:text/html,<html></html>", "data:text/html,<html></html>"},
      {"weird-scheme://this.is.a.url", "weird-scheme://this.is.a.url"},
  };
  for (const auto& [input, output] : cases) {
    GURL url(input);
    UpgradeInsecureRequest(&url);
    CheckEq(url.spec(), GURL(output).spec(), input);
  }
}

void ReportViolations() {
  Trace trace("NoDirective, ReportViolation, DirectiveFallback");
  {
    CSPContextTest context;
    Check(Allows(EmptyCSP(), CSPDirectiveName::kFormAction,
                 GURL("http://www.example.com"), context),
          "no directive allows");
    CheckEq(context.violations().size(), 0u, "no violation");
  }
  {
    CSPContextTest context;
    const ContentSecurityPolicy policy = BuildPolicy(
        CSPDirectiveName::kFormAction, {BuildCSPSource("", "www.example.com")});
    Check(!Allows(policy, CSPDirectiveName::kFormAction,
                  GURL("http://www.not-example.com"), context,
                  GURL("http://www.example.com")),
          "form-action blocks");
    CheckEq(context.violations().size(), 1u, "violations");
    if (!context.violations().empty()) {
      CheckEq(context.violations()[0].console_message,
              "Sending form data to 'http://www.example.com/' violates the "
              "following Content Security Policy directive: \"form-action "
              "www.example.com\". The request has been blocked.\n",
              "message");
    }
  }
  const auto allow_host = [](const char* host) {
    CSPSourceList list;
    list.sources.push_back(BuildCSPSource("http", host));
    return list;
  };
  {
    CSPContextTest context;
    ContentSecurityPolicy policy = EmptyCSP();
    policy.directives[CSPDirectiveName::kDefaultSrc] = allow_host("a.com");
    Check(!Allows(policy, CSPDirectiveName::kFrameSrc, GURL("http://b.com"),
                  context),
          "default-src blocks");
    CheckEq(context.violations().size(), 1u, "violations");
    if (!context.violations().empty()) {
      Check(context.violations()[0].console_message.contains(
                "Note that 'frame-src' was not explicitly set, so "
                "'default-src' is used as a fallback."),
            "default-src note");
    }
    Check(Allows(policy, CSPDirectiveName::kFrameSrc, GURL("http://a.com"),
                 context),
          "default-src allows");
  }
  {
    CSPContextTest context;
    ContentSecurityPolicy policy = EmptyCSP();
    policy.directives[CSPDirectiveName::kChildSrc] = allow_host("a.com");
    Check(!Allows(policy, CSPDirectiveName::kFrameSrc, GURL("http://b.com"),
                  context),
          "child-src blocks");
    CheckEq(context.violations().size(), 1u, "violations");
    if (!context.violations().empty()) {
      Check(context.violations()[0].console_message.contains(
                "Note that 'frame-src' was not explicitly set, so "
                "'child-src' is used as a fallback."),
            "child-src note");
    }
    Check(Allows(policy, CSPDirectiveName::kFrameSrc, GURL("http://a.com"),
                 context),
          "child-src allows");
  }
  {
    CSPContextTest context;
    ContentSecurityPolicy policy = EmptyCSP();
    policy.directives[CSPDirectiveName::kFrameSrc] = allow_host("a.com");
    policy.directives[CSPDirectiveName::kChildSrc] = allow_host("b.com");
    Check(Allows(policy, CSPDirectiveName::kFrameSrc, GURL("http://a.com"),
                 context),
          "frame-src allows");
    Check(!Allows(policy, CSPDirectiveName::kFrameSrc, GURL("http://b.com"),
                  context),
          "frame-src blocks");
    CheckEq(context.violations().size(), 1u, "violations");
    if (!context.violations().empty()) {
      Check(!context.violations()[0].console_message.contains(
                "Note that 'frame-src' was not explicitly set"),
            "no note");
    }
  }
}

void AllowedWhenBypassingCSP() {
  Trace trace("Requests/Filesystem/BlobAllowedWhenBypassingCSP");
  for (const auto& [allowed, blocked] :
       {std::pair<const char*, const char*>{"https://example.com/",
                                            "https://not-example.com/"},
        {"filesystem:https://example.com/file.txt",
         "filesystem:https://not-example.com/file.txt"},
        {"blob:https://example.com/", "blob:https://not-example.com/"}}) {
    Trace case_trace(allowed);
    CSPContextTest context;
    const ContentSecurityPolicy policy = DefaultSrc("https", "example.com");
    const bool plain = std::string_view(allowed).starts_with("https:");
    Check(Allows(policy, CSPDirectiveName::kFrameSrc, GURL(allowed), context) ==
              plain,
          "same host before");
    Check(!Allows(policy, CSPDirectiveName::kFrameSrc, GURL(blocked), context),
          "other host before");
    context.AddSchemeToBypassCSP("https");
    Check(Allows(policy, CSPDirectiveName::kFrameSrc, GURL(allowed), context),
          "same host bypassing");
    Check(Allows(policy, CSPDirectiveName::kFrameSrc, GURL(blocked), context),
          "other host bypassing");
  }
}

void ParseSandbox() {
  Trace trace("ParseSandbox");
  const std::vector<ContentSecurityPolicy> policies =
      ParseCSP("sandbox allow-downloads allow-scripts");
  CheckEq(RawDirective(policies[0], CSPDirectiveName::kSandbox),
          "allow-downloads allow-scripts", "raw");
  Check(policies[0].sandbox ==
            (~SandboxFlags::kDownloads & ~SandboxFlags::kScripts &
             ~SandboxFlags::kAutomaticFeatures),
        "flags");
}

IntegrityMetadata Sha256(std::vector<uint8_t> value) {
  return IntegrityMetadata(IntegrityAlgorithm::kSha256, std::move(value));
}

void ParseSerializedSourceList() {
  Trace trace("ParseSerializedSourceList");
  {
    Trace case_trace("script-src-v2 is no directive");
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(
        "script-src-v2 'sha256-YWJj' 'nonce-cde' 'sha256-QUJD' "
        "'url-sha256-Y2Q='");
    CheckEq(policies[0].directives.size(), 0u, "directives");
    CheckEq(policies[0].raw_directives.size(), 0u, "raw directives");
    if (!policies[0].parsing_errors.empty()) {
      CheckEq(policies[0].parsing_errors[0],
              "Unrecognized Content-Security-Policy directive 'script-src-v2'.",
              "error");
    }
  }
  const auto nonces = [](std::vector<std::string> list) {
    CSPSourceList csp;
    csp.nonces = std::move(list);
    return csp;
  };
  const auto hashes_and_nonce = [] {
    CSPSourceList csp;
    csp.hashes = {Sha256({'a', 'b', 'c'}), Sha256({'A', 'B', 'C'})};
    csp.nonces = {"cde"};
    return csp;
  };
  const auto with = [](void (*set)(CSPSourceList&)) {
    CSPSourceList csp;
    set(csp);
    return csp;
  };
  constexpr std::string_view kWrong =
      "The source list for the Content Security Policy directive 'script-src' "
      "contains an invalid source: ''wrong''. It will be ignored.";
  constexpr std::string_view kNoneAlongside =
      "The Content-Security-Policy directive 'script-src' contains the keyword "
      "'none' alongside with other source expressions. The keyword 'none' must "
      "be the only source expression in the directive value, otherwise it is "
      "ignored.";
  const struct {
    std::string value;
    CSPSourceList expected;
    std::string_view expected_error;
  } cases[] = {
      {"'nonce-a' 'nonce-a=' 'nonce-a==' 'nonce-a===' 'nonce-==' 'nonce-' "
       "'nonce 'nonce-cde' 'nonce-cde=' 'nonce-cde==' 'nonce-cde==='",
       nonces({"a", "a=", "a==", "cde", "cde=", "cde=="}),
       "The source list for the Content Security Policy directive "
       "'script-src' contains an invalid source: ''nonce-a===''. It will be "
       "ignored."},
      {"'sha256-'", CSPSourceList(),
       "The source list for the Content Security Policy directive "
       "'script-src' contains an invalid source: ''sha256-''. It will be "
       "ignored."},
      {"'sha256-YWJj' 'nonce-cde' 'sha256-QUJD'", hashes_and_nonce(), ""},
      {"'sha256-YWJj' 'nonce-cde' 'sha256-QUJD' 'url-sha256-Y2Q='",
       [&] {
         CSPSourceList csp = hashes_and_nonce();
         csp.url_hashes = {Sha256({'c', 'd'})};
         return csp;
       }(),
       ""},
      {"'sha256-YWJj' 'nonce-cde' 'sha256-QUJD' 'eval-sha256-Y2Q='",
       [&] {
         CSPSourceList csp = hashes_and_nonce();
         csp.eval_hashes = {Sha256({'c', 'd'})};
         return csp;
       }(),
       ""},
      {"'none' ", CSPSourceList(), ""},
      {"'none' 'self'", with([](CSPSourceList& csp) { csp.allow_self = true; }),
       kNoneAlongside},
      {"'self' 'none'", with([](CSPSourceList& csp) { csp.allow_self = true; }),
       kNoneAlongside},
      {"'none' 'report-sample'",
       with([](CSPSourceList& csp) { csp.report_sample = true; }), ""},
      {"'none' 'self' 'report-sample'", with([](CSPSourceList& csp) {
         csp.allow_self = true;
         csp.report_sample = true;
       }),
       kNoneAlongside},
      {"'none' 'report-sha256'", with([](CSPSourceList& csp) {
         csp.report_hash_algorithm = IntegrityAlgorithm::kSha256;
       }),
       kNoneAlongside},
      {"'none' 'report-sha384'", with([](CSPSourceList& csp) {
         csp.report_hash_algorithm = IntegrityAlgorithm::kSha384;
       }),
       kNoneAlongside},
      {"'none' 'report-sha512'", with([](CSPSourceList& csp) {
         csp.report_hash_algorithm = IntegrityAlgorithm::kSha512;
       }),
       kNoneAlongside},
      {"'self'", with([](CSPSourceList& csp) { csp.allow_self = true; }), ""},
      {"'wrong' *", with([](CSPSourceList& csp) { csp.allow_star = true; }),
       kWrong},
      {"'wrong' 'unsafe-inline'",
       with([](CSPSourceList& csp) { csp.allow_inline = true; }), kWrong},
      {"'wrong' 'unsafe-eval'",
       with([](CSPSourceList& csp) { csp.allow_eval = true; }), kWrong},
      {"'wrong' 'wasm-eval'",
       with([](CSPSourceList& csp) { csp.allow_wasm_eval = true; }), kWrong},
      {"'wrong' 'wasm-unsafe-eval'",
       with([](CSPSourceList& csp) { csp.allow_wasm_unsafe_eval = true; }),
       kWrong},
      {"'wrong' 'strict-dynamic'",
       with([](CSPSourceList& csp) { csp.allow_dynamic = true; }), kWrong},
      {"'wrong' 'unsafe-hashes'",
       with([](CSPSourceList& csp) { csp.allow_unsafe_hashes = true; }),
       kWrong},
      {"'wrong' 'report-sample'",
       with([](CSPSourceList& csp) { csp.report_sample = true; }), kWrong},
      {"'wrong' 'strict-dynamic-url'",
       with([](CSPSourceList& csp) { csp.allow_dynamic_url = true; }), kWrong},
      {"'trusted-types-eval'",
       with([](CSPSourceList& csp) { csp.allow_trusted_types_eval = true; }),
       ""},
      {"'wrong' 'trusted-types-eval'",
       with([](CSPSourceList& csp) { csp.allow_trusted_types_eval = true; }),
       kWrong},
  };
  for (const auto& test : cases) {
    Trace case_trace(test.value);
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP(base::StrCat({"script-src  ", test.value}));
    Check(Directive(policies[0], CSPDirectiveName::kScriptSrc) == test.expected,
          "source list");
    CheckEq(RawDirective(policies[0], CSPDirectiveName::kScriptSrc),
            base::TrimString(test.value, " ", base::TRIM_ALL), "raw");
    if (test.expected_error.empty()) {
      CheckEq(policies[0].parsing_errors.size(), 0u, "errors");
    } else if (policies[0].parsing_errors.empty()) {
      Check(false, "an error");
    } else {
      CheckEq(policies[0].parsing_errors[0], test.expected_error, "error");
    }
  }
}

void ParseHash() {
  Trace trace("ParseHash");
  const struct {
    const char* hash;
    IntegrityAlgorithm expected_algorithm;
    std::vector<uint8_t> expected_hash;
  } cases[] = {
      // abc => YWJj, ABC => QUJD, cd => Y2Q=, abcd => YWJjZA==, with and
      // without padding. An empty expected hash means an invalid one.
      {"'sha256-YWJj'", IntegrityAlgorithm::kSha256, {'a', 'b', 'c'}},
      {"'sha256-QUJD'", IntegrityAlgorithm::kSha256, {'A', 'B', 'C'}},
      {"'sha256", IntegrityAlgorithm::kSha256, {}},
      {"'sha256-'", IntegrityAlgorithm::kSha256, {}},
      {"'sha384-YWJj'", IntegrityAlgorithm::kSha384, {'a', 'b', 'c'}},
      {"'sha512-YWJjZA'", IntegrityAlgorithm::kSha512, {'a', 'b', 'c', 'd'}},
      {"'sha-YWJj'", IntegrityAlgorithm::kSha256, {}},
      {"'sha256-*'", IntegrityAlgorithm::kSha256, {}},
      {"'sha-256-Y2Q'", IntegrityAlgorithm::kSha256, {'c', 'd'}},
      {"'sha-384-Y2Q='", IntegrityAlgorithm::kSha384, {'c', 'd'}},
      {"'sha-512-Y2Q='", IntegrityAlgorithm::kSha512, {'c', 'd'}},
      // Not base64.
      {"'sha256-ABCDE'", IntegrityAlgorithm::kSha256, {}},
      {"'sha256--__'", IntegrityAlgorithm::kSha256, {0xfb, 0xff}},
      {"'sha256-++/'", IntegrityAlgorithm::kSha256, {0xfb, 0xef}},
      {"'sha256-YWJj", IntegrityAlgorithm::kSha256, {}},
      {"'sha111-YWJj'", IntegrityAlgorithm::kSha256, {}},
      {"'sha256-ABC('", IntegrityAlgorithm::kSha256, {}},
  };
  for (const auto& test : cases) {
    Trace case_trace(test.hash);
    const std::vector<ContentSecurityPolicy> policies =
        ParseCSP(base::StrCat({"script-src ", test.hash}));
    const std::vector<IntegrityMetadata>& hashes =
        Directive(policies[0], CSPDirectiveName::kScriptSrc).hashes;
    if (test.expected_hash.empty()) {
      CheckEq(hashes.size(), 0u, "invalid");
      continue;
    }
    CheckEq(hashes.size(), 1u, "one hash");
    if (hashes.size() == 1) {
      Check(hashes[0].algorithm == test.expected_algorithm, "algorithm");
      Check(hashes[0].value == test.expected_hash, "value");
    }
  }
}

void ParseInlineSpeculationRules() {
  Trace trace("ParseInlineSpeculationRules");
  for (const auto& [header, directive] :
       {std::pair<const char*, CSPDirectiveName>{
            "script-src 'inline-speculation-rules'",
            CSPDirectiveName::kScriptSrc},
        {"script-src-elem 'inline-speculation-rules'",
         CSPDirectiveName::kScriptSrcElem}}) {
    Trace case_trace(header);
    const std::vector<ContentSecurityPolicy> policies = ParseCSP(header);
    Check(Directive(policies[0], directive).allow_inline_speculation_rules,
          "allowed");
    CheckEq(policies[0].parsing_errors.size(), 0u, "errors");
  }
  const std::vector<ContentSecurityPolicy> policies =
      ParseCSP("img-src 'inline-speculation-rules'");
  CheckEq(policies[0].directives.size(), 1u, "img-src");
  Check(!Directive(policies[0], CSPDirectiveName::kImgSrc)
             .allow_inline_speculation_rules,
        "not in img-src");
  CheckEq(policies[0].parsing_errors.size(), 1u, "errors");
  if (!policies[0].parsing_errors.empty()) {
    CheckEq(policies[0].parsing_errors[0],
            "The Content-Security-Policy directive 'img-src' contains "
            "''inline-speculation-rules'' as a source expression that is "
            "permitted only for 'script-src' and 'script-src-elem' directives. "
            "It will be ignored.",
            "error");
  }
}

void InvalidPolicies() {
  Trace trace("InvalidPolicyIn*");
  {
    const ContentSecurityPolicy policy = ParseOneCspReportOnly("sandbox");
    Check(policy.sandbox == SandboxFlags::kNone, "report-only sandbox");
    CheckEq(policy.parsing_errors.size(), 1u, "errors");
    if (!policy.parsing_errors.empty()) {
      CheckEq(policy.parsing_errors[0],
              "The Content Security Policy directive 'sandbox' is ignored when "
              "delivered in a report-only policy.",
              "error");
    }
  }
  for (const char* name :
       {"upgrade-insecure-requests", "treat-as-public-address"}) {
    const ContentSecurityPolicy policy = ParseOneCspReportOnly(name);
    Check(!policy.upgrade_insecure_requests && !policy.treat_as_public_address,
          name);
    CheckEq(policy.parsing_errors.size(), 1u, "errors");
    if (!policy.parsing_errors.empty()) {
      CheckEq(policy.parsing_errors[0],
              base::StrCat({"The Content Security Policy directive '", name,
                            "' is ignored when delivered in a report-only "
                            "policy."}),
              "error");
    }
  }
  for (const auto& [header, name] :
       {std::pair<const char*, const char*>{
            "frame-ancestors https://www.example.org; script-src 'none'",
            "frame-ancestors"},
        {"report-uri https://www.example.org; script-src 'none'", "report-uri"},
        {"sandbox; script-src 'none'", "sandbox"},
        {"treat-as-public-address; script-src 'none'",
         "treat-as-public-address"}}) {
    Trace case_trace(header);
    const std::vector<ContentSecurityPolicy> policies = ParseMeta(header);
    CheckEq(policies.size(), 1u, "policies");
    const ContentSecurityPolicy& policy = policies[0];
    CheckEq(policy.directives.size(), 1u, "directives");
    Check(Directive(policy, CSPDirectiveName::kScriptSrc).sources.empty(),
          "script-src 'none'");
    Check(policy.sandbox == SandboxFlags::kNone, "no sandbox");
    Check(!policy.treat_as_public_address, "not public");
    CheckEq(policy.parsing_errors.size(), 1u, "errors");
    if (!policy.parsing_errors.empty()) {
      CheckEq(policy.parsing_errors[0],
              base::StrCat({"The Content Security Policy directive '", name,
                            "' is ignored when delivered via a <meta> "
                            "element."}),
              "error");
    }
  }
}

// csp_source_unittest.cc, in both contexts.

// A 'self' that matches no URL.
const CSPSource& NoSelf() {
  static const base::NoDestructor<CSPSource> no_self;
  return *no_self;
}

CSPSource ParsedSource(std::string_view raw) {
  return Directive(ParseCSP(base::StrCat({"script-src ", raw}))[0],
                   CSPDirectiveName::kScriptSrc)
      .sources[0];
}

void SourceTests(CSPSourceContext context) {
  const bool permissions_policy =
      context == CSPSourceContext::kPermissionsPolicy;
  Trace trace(permissions_policy ? "CSPSourceTest/PermissionsPolicy"
                                 : "CSPSourceTest/ContentSecurityPolicy");
  const auto allow = [context](const CSPSource& source, const char* url,
                               const CSPSource& self_source = NoSelf(),
                               bool is_redirect = false) {
    return CheckCSPSource(source, GURL(url), self_source, context, is_redirect);
  };
  {
    Trace t("BasicMatching");
    const CSPSource source("http", "example.com", 8000, "/foo/", false, false);
    Check(allow(source, "http://example.com:8000/foo/"), "1");
    Check(allow(source, "http://example.com:8000/foo/bar"), "2");
    Check(allow(source, "HTTP://EXAMPLE.com:8000/foo/BAR"), "3");
    Check(!allow(source, "http://example.com:8000/bar/"), "4");
    Check(!allow(source, "https://example.com:8000/bar/"), "5");
    Check(!allow(source, "http://example.com:9000/bar/"), "6");
    Check(!allow(source, "HTTP://example.com:8000/FOO/bar"), "7");
    Check(!allow(source, "HTTP://example.com:8000/FOO/BAR"), "8");
  }
  {
    Trace t("AllowScheme");
    {
      const CSPSource source = Host("http", "");
      Check(allow(source, "http://a.com"), "http http");
      Check(allow(source, "https://a.com"), "http https");
      Check(allow(source, "https://a.com:80"), "http https:80");
      Check(!allow(source, "ftp://a.com"), "http ftp");
      Check(!allow(source, "ws://a.com"), "http ws");
      Check(!allow(source, "wss://a.com"), "http wss");
    }
    {
      const CSPSource source = Host("ws", "");
      Check(!allow(source, "http://a.com"), "ws http");
      Check(!allow(source, "https://a.com"), "ws https");
      Check(!allow(source, "ftp://a.com"), "ws ftp");
      Check(allow(source, "ws://a.com"), "ws ws");
      Check(allow(source, "wss://a.com"), "ws wss");
    }
    Check(allow(Host("ftp", ""), "ftp://a.com"), "ftp ftp");
    Check(!allow(Host("ftp", ""), "http://a.com"), "ftp http");
    Check(allow(Host("https", ""), "https://a.com"), "https https");
    Check(!allow(Host("https", ""), "http://a.com"), "https http");
    Check(allow(Host("wss", ""), "wss://a.com"), "wss wss");
    Check(!allow(Host("wss", ""), "ws://a.com"), "wss ws");
    {
      const CSPSource source = Host("", "a.com");
      Check(!allow(source, "http://a.com"), "no scheme, no self");
      const CSPSource http_self("http", "a.com", 80, "", false, false);
      Check(allow(source, "http://a.com", http_self), "self http: http");
      Check(allow(source, "https://a.com", http_self) == !permissions_policy,
            "self http: https");
      Check(!allow(source, "ftp://a.com", http_self), "self http: ftp");
      const CSPSource https_self("https", "a.com", 443, "", false, false);
      Check(!allow(source, "http://a.com", https_self), "self https: http");
      Check(allow(source, "https://a.com", https_self), "self https: https");
      Check(!allow(source, "ftp://a.com", https_self), "self https: ftp");
      const CSPSource ftp_self("ftp", "a.com", 21, "", false, false);
      Check(!allow(source, "http://a.com", ftp_self), "self ftp: http");
      Check(allow(source, "ftp://a.com", ftp_self), "self ftp: ftp");
      const CSPSource unique_self("non-standard-scheme", "a.com",
                                  url::PORT_UNSPECIFIED, "", false, false);
      Check(!allow(source, "http://a.com", unique_self), "self unique: http");
      Check(!allow(source, "non-standard-scheme://a.com", unique_self),
            "self unique: its scheme");
      Check(!allow(source, "http://a.com"), "opaque self: http");
      Check(!allow(source, "data:text/html,hello"), "opaque self: data");
    }
  }
  {
    Trace t("AllowHost");
    const CSPSource self_source("http", "example.com", 80, "", false, false);
    {
      const CSPSource source("http", "", url::PORT_UNSPECIFIED, "", true,
                             false);
      Check(allow(source, "http://a.com", self_source), "* a.com");
      Check(allow(source, "http://.", self_source), "* .");
    }
    {
      const CSPSource source("", "foo.bar", url::PORT_UNSPECIFIED, "", true,
                             false);
      Check(!allow(source, "http://a.com", self_source), "*.foo.bar a.com");
      Check(!allow(source, "http://bar", self_source), "*.foo.bar bar");
      Check(!allow(source, "http://foo.bar", self_source), "*.foo.bar foo.bar");
      Check(!allow(source, "http://o.bar", self_source), "*.foo.bar o.bar");
      Check(allow(source, "http://*.foo.bar", self_source),
            "*.foo.bar *.foo.bar");
      Check(allow(source, "http://sub.foo.bar", self_source),
            "*.foo.bar sub.foo.bar");
      Check(allow(source, "http://sub.sub.foo.bar", self_source),
            "*.foo.bar sub.sub.foo.bar");
      Check(allow(source, "http://.foo.bar", self_source),
            "*.foo.bar .foo.bar");
    }
    {
      const CSPSource source("", "foo.bar", url::PORT_UNSPECIFIED, "", false,
                             false);
      Check(allow(source, "http://foo.bar", self_source), "foo.bar foo.bar");
      Check(!allow(source, "http://sub.foo.bar", self_source),
            "foo.bar sub.foo.bar");
      Check(!allow(source, "http://bar", self_source), "foo.bar bar");
      Check(!allow(source, "http://.foo.bar", self_source), "foo.bar .foo.bar");
    }
  }
  {
    Trace t("AllowPort");
    const CSPSource self_source("http", "example.com", 80, "", false, false);
    {
      const CSPSource source = Host("", "a.com");
      Check(allow(source, "http://a.com:80", self_source), "1");
      Check(!allow(source, "http://a.com:8080", self_source), "2");
      Check(!allow(source, "http://a.com:443", self_source), "3");
      Check(!allow(source, "https://a.com:80", self_source), "4");
      Check(!allow(source, "https://a.com:8080", self_source), "5");
      Check(allow(source, "https://a.com:443", self_source) ==
                !permissions_policy,
            "6");
      Check(!allow(source, "unknown://a.com:80", self_source), "7");
      Check(allow(source, "http://a.com", self_source), "8");
      Check(allow(source, "https://a.com", self_source) == !permissions_policy,
            "9");
    }
    {
      const CSPSource source("", "a.com", url::PORT_UNSPECIFIED, "", false,
                             true);
      Check(allow(source, "http://a.com", self_source), ":* 1");
      Check(allow(source, "http://a.com:80", self_source), ":* 2");
      Check(allow(source, "http://a.com:8080", self_source), ":* 3");
      Check(allow(source, "https://a.com:8080", self_source) ==
                !permissions_policy,
            ":* 4");
      Check(
          allow(source, "https://a.com:0", self_source) == !permissions_policy,
          ":* 5");
      Check(allow(source, "https://a.com", self_source) == !permissions_policy,
            ":* 6");
    }
    {
      const CSPSource source("", "a.com", 80, "", false, false);
      Check(allow(source, "http://a.com:80", self_source), ":80 1");
      Check(allow(source, "http://a.com", self_source), ":80 2");
      Check(!allow(source, "http://a.com:8080", self_source), ":80 3");
      Check(allow(source, "https://a.com", self_source) == !permissions_policy,
            ":80 4");
      Check(allow(source, "https://a.com:443", self_source) ==
                !permissions_policy,
            ":80 upgrade");
      Check(!allow(source, "http://a.com:443", self_source),
            ":80 port only upgrade");
    }
    {
      const CSPSource source("http", "", 111, "", true, false);
      Check(allow(source, "http://a.com:111", self_source), "*:111 111");
      Check(!allow(source, "http://a.com:222", self_source), "*:111 222");
    }
  }
  {
    Trace t("AllowPath");
    const CSPSource self_source("http", "example.com", 80, "", false, false);
    {
      const CSPSource source =
          Host("", "a.com", url::PORT_UNSPECIFIED, "/path/to/file");
      Check(allow(source, "http://a.com/path/to/file", self_source), "file 1");
      Check(!allow(source, "http://a.com/path/to/", self_source), "file 2");
      Check(!allow(source, "http://a.com/path/to/file/subpath", self_source),
            "file 3");
      Check(!allow(source, "http://a.com/path/to/something", self_source),
            "file 4");
      Check(!allow(source, "http://a.com/", self_source), "file 5");
      Check(!allow(source, "http://a.com", self_source), "file 6");
    }
    {
      const CSPSource source =
          Host("", "a.com", url::PORT_UNSPECIFIED, "/path/to/");
      Check(allow(source, "http://a.com/path/to/file", self_source), "dir 1");
      Check(allow(source, "http://a.com/path/to/", self_source), "dir 2");
      Check(!allow(source, "http://a.com/path/", self_source), "dir 3");
      Check(!allow(source, "http://a.com/path/to", self_source), "dir 4");
      Check(!allow(source, "http://a.com/", self_source), "dir 5");
      Check(!allow(source, "http://a.com", self_source), "dir 6");
    }
    for (const char* path : {"", "/"}) {
      const CSPSource source = Host("", "a.com", url::PORT_UNSPECIFIED, path);
      Check(allow(source, "http://a.com/path/to/file", self_source), path);
      Check(allow(source, "http://a.com/path/to/", self_source), path);
      Check(allow(source, "http://a.com/", self_source), path);
      Check(allow(source, "http://a.com", self_source), path);
    }
    {
      const CSPSource source =
          Host("http", "a.com", url::PORT_UNSPECIFIED, "/Hello G\xC3\xBCnter");
      Check(allow(source, "http://a.com/Hello%20G%C3%BCnter", self_source),
            "encoded");
      Check(allow(source, "http://a.com/Hello G\xC3\xBCnter", self_source),
            "not encoded");
    }
    {
      const CSPSource source("http", "", url::PORT_UNSPECIFIED, "/allowed-path",
                             true, false);
      Check(allow(source, "http://a.com/allowed-path", self_source),
            "* allowed");
      Check(!allow(source, "http://a.com/disallowed-path", self_source),
            "* disallowed");
    }
  }
  {
    Trace t("RedirectMatching");
    const CSPSource source("http", "a.com", 8000, "/bar/", false, false);
    Check(allow(source, "http://a.com:8000/", NoSelf(), true), "1");
    Check(allow(source, "http://a.com:8000/foo", NoSelf(), true), "2");
    Check(!allow(source, "https://a.com:8000/foo", NoSelf(), true), "3");
    Check(!allow(source, "http://not-a.com:8000/foo", NoSelf(), true), "4");
    Check(!allow(source, "http://a.com:9000/foo/", NoSelf(), false), "5");
  }
  {
    Trace t("ToString");
    CheckEq(ToString(Host("http", "")), "http:", "scheme");
    CheckEq(ToString(Host("http", "a.com")), "http://a.com", "scheme and host");
    CheckEq(ToString(Host("", "a.com")), "a.com", "host");
    CheckEq(ToString(Host("", "a.com", url::PORT_UNSPECIFIED, "", true)),
            "*.a.com", "wildcard host");
    CheckEq(ToString(Host("", "", url::PORT_UNSPECIFIED, "", true)), "*",
            "wildcard");
    CheckEq(ToString(Host("", "a.com", 80)), "a.com:80", "port");
    CheckEq(ToString(Host("", "a.com", url::PORT_UNSPECIFIED, "", false, true)),
            "a.com:*", "wildcard port");
    CheckEq(ToString(Host("", "a.com", url::PORT_UNSPECIFIED, "/path")),
            "a.com/path", "path");
  }
  {
    Trace t("UpgradeRequests");
    const CSPSource source("http", "a.com", 80, "", false, false);
    Check(allow(source, "http://a.com:80", NoSelf(), true), "1");
    Check(!allow(source, "https://a.com:80", NoSelf(), true), "2");
    Check(!allow(source, "http://a.com:443", NoSelf(), true), "3");
    Check(allow(source, "https://a.com:443", NoSelf(), true) ==
              !permissions_policy,
          "4");
    Check(allow(source, "https://a.com", NoSelf(), true) == !permissions_policy,
          "5");
  }
  {
    Trace t("CustomSchemeWithHost, CustomScheme");
    const CSPSource with_host = ParsedSource("custom-scheme://a/b");
    CheckEq(with_host.host, "a", "host");
    Check(!allow(with_host, "custom-scheme://a/b"), "with a host");
    const CSPSource scheme_only = ParsedSource("custom-scheme:");
    Check(allow(scheme_only, "custom-scheme://a/b"), "scheme only");
    Check(!allow(scheme_only, "other-scheme://a/b"), "other scheme");
  }
}

// csp_source_list_unittest.cc

void SourceListTests() {
  Trace trace("CSPSourceList");
  const CSPSource self("http", "example.com", 80, "", false, false);
  const auto allow = [](const CSPSourceList& list, const char* url,
                        const CSPSource& self_source) {
    return CheckCSPSourceList(list, GURL(url), self_source, false);
  };
  {
    Trace t("MultipleSource");
    CSPSourceList list;
    list.sources = {Host("", "a.com"), Host("", "b.com")};
    Check(allow(list, "http://a.com", self).IsAllowed(), "a.com");
    Check(allow(list, "http://b.com", self).IsAllowed(), "b.com");
    Check(!allow(list, "http://c.com", self).IsAllowed(), "c.com");
  }
  {
    Trace t("AllowStar");
    CSPSourceList list;
    list.allow_star = true;
    Check(allow(list, "http://not-example.com", self) ==
              CSPCheckResult::Allowed(),
          "http");
    Check(allow(list, "https://not-example.com", self) ==
              CSPCheckResult::Allowed(),
          "https");
    Check(allow(list, "ws://not-example.com", self) ==
              CSPCheckResult::AllowedOnlyIfWildcardMatchesWs(),
          "ws");
    Check(allow(list, "wss://not-example.com", self) ==
              CSPCheckResult::AllowedOnlyIfWildcardMatchesWs(),
          "wss");
    Check(
        allow(list, "ftp://not-example.com", self) == CSPCheckResult::Blocked(),
        "ftp");
    Check(allow(list, "file://not-example.com", self) ==
              CSPCheckResult::Blocked(),
          "file");
    Check(
        allow(list, "applewebdata://a.test", self) == CSPCheckResult::Blocked(),
        "applewebdata");
    const CSPSource file("file", "example.com", url::PORT_UNSPECIFIED, "",
                         false, false);
    Check(allow(list, "file://not-example.com", file).IsAllowed(),
          "file self: file");
    Check(!allow(list, "applewebdata://a.test", file).IsAllowed(),
          "file self: applewebdata");
  }
  {
    Trace t("AllowSelf");
    CSPSourceList list;
    list.allow_self = true;
    Check(allow(list, "http://example.com", self).IsAllowed(), "http");
    Check(!allow(list, "http://not-example.com", self).IsAllowed(), "other");
    Check(allow(list, "https://example.com", self).IsAllowed(), "https");
    Check(!allow(list, "ws://example.com", self).IsAllowed(), "ws");
  }
  {
    Trace t("AllowStarAndSelf");
    const CSPSource https_self("https", "a.com", 443, "", false, false);
    CSPSourceList list;
    list.allow_self = true;
    Check(!allow(list, "http://b.com", https_self).IsAllowed(), "self");
    list.allow_self = false;
    list.allow_star = true;
    Check(allow(list, "http://b.com", https_self).IsAllowed(), "star");
    list.allow_self = true;
    Check(allow(list, "http://b.com", https_self).IsAllowed(), "both");
  }
  {
    Trace t("AllowSelfWithUnspecifiedPort");
    CSPSourceList list;
    list.allow_self = true;
    Check(allow(list, "https://example.com/print.pdf",
                CSPSource("https", "example.com", 443, "", false, false))
              .IsAllowed(),
          "443");
  }
  {
    Trace t("AllowNone");
    const CSPSourceList list;
    Check(!allow(list, "http://example.com", self).IsAllowed(), "1");
    Check(!allow(list, "https://example.test/", self).IsAllowed(), "2");
  }
  {
    Trace t("SelfIsUnique");
    CSPSourceList list;
    list.allow_self = true;
    const CSPSource a_self("http", "a.com", 80, "", false, false);
    Check(allow(list, "http://a.com", a_self).IsAllowed(), "a.com");
    Check(!allow(list, "data:text/html,hello", a_self).IsAllowed(), "data");
    const CSPSource no_self("", "", url::PORT_UNSPECIFIED, "", false, false);
    Check(!allow(list, "http://a.com", no_self).IsAllowed(), "no self a.com");
    Check(!allow(list, "data:text/html,hello", no_self).IsAllowed(),
          "no self data");
  }
}

// csp_context_unittest.cc

CSPCheckResult IsAllowed(
    CSPContextTest& context,
    const std::vector<ContentSecurityPolicy>& policies,
    CSPDirectiveName directive,
    const char* url,
    const char* url_before_redirects,
    CSPContext::CheckCSPDisposition disposition =
        CSPContext::CheckCSPDisposition::kCheckAllCsp,
    const SourceLocation& source_location = SourceLocation()) {
  return context.IsAllowedByCsp(policies, directive, GURL(url),
                                GURL(url_before_redirects), false,
                                source_location, disposition);
}

void ContextTests() {
  Trace trace("CSPContextTest");
  const CSPSource self_source("http", "example.com", 80, "", false, false);
  {
    Trace t("SchemeShouldBypassCSP");
    CSPContextTest context;
    std::vector<ContentSecurityPolicy> policies;
    policies.push_back(BuildPolicy(CSPDirectiveName::kDefaultSrc,
                                   {BuildCSPSource("", "example.com")},
                                   self_source));
    Check(!IsAllowed(context, policies, CSPDirectiveName::kFrameSrc,
                     "data:text/html,<html></html>", "")
               .IsAllowed(),
          "data blocked");
    context.AddSchemeToBypassCSP("data");
    Check(IsAllowed(context, policies, CSPDirectiveName::kFrameSrc,
                    "data:text/html,<html></html>", "")
              .IsAllowed(),
          "data bypasses");
  }
  {
    Trace t("MultiplePolicies");
    CSPContextTest context;
    std::vector<ContentSecurityPolicy> policies;
    policies.push_back(
        BuildPolicy(CSPDirectiveName::kFrameSrc,
                    {BuildCSPSource("", "a.com"), BuildCSPSource("", "b.com")},
                    self_source));
    policies.push_back(
        BuildPolicy(CSPDirectiveName::kFrameSrc,
                    {BuildCSPSource("", "a.com"), BuildCSPSource("", "c.com")},
                    self_source));
    Check(IsAllowed(context, policies, CSPDirectiveName::kFrameSrc,
                    "http://a.com", "http://a.com")
              .IsAllowed(),
          "a.com");
    for (const char* url : {"http://b.com", "http://c.com", "http://d.com"}) {
      Check(!IsAllowed(context, policies, CSPDirectiveName::kFrameSrc, url, url)
                 .IsAllowed(),
            url);
    }
  }
  {
    Trace t("SanitizeDataForUseInCspViolation");
    CSPContextTest context;
    const CSPSource a_self("http", "a.com", 80, "", false, false);
    std::vector<ContentSecurityPolicy> policies;
    policies.push_back(BuildPolicy(
        CSPDirectiveName::kFrameSrc,
        {Host("", "a.com", url::PORT_UNSPECIFIED, "/iframe")}, a_self));
    policies.push_back(BuildPolicy(
        CSPDirectiveName::kFormAction,
        {Host("", "a.com", url::PORT_UNSPECIFIED, "/form")}, a_self));
    const char* blocked_url = "http://a.com/login?password=1234";
    const char* original_url = "http://b.com/login?password=1234";
    SourceLocation source_location;
    source_location.url = "http://a.com/login";
    source_location.line = 10u;
    source_location.column = 20u;
    const auto check_violation =
        [&](size_t index, std::string_view url, std::string_view location_url,
            uint32_t line, uint32_t column, std::string_view message) {
          CheckEq(context.violations().size(), index + 1, "violations");
          if (context.violations().size() != index + 1) {
            return;
          }
          const CSPViolation& violation = context.violations()[index];
          CheckEq(violation.blocked_url.spec(), url, "blocked URL");
          CheckEq(violation.source_location.url, location_url, "source URL");
          Check(violation.source_location.line == line &&
                    violation.source_location.column == column,
                "line and column");
          CheckEq(violation.console_message, message, "message");
        };
    Check(
        !IsAllowed(context, policies, CSPDirectiveName::kFrameSrc, blocked_url,
                   original_url, CSPContext::CheckCSPDisposition::kCheckAllCsp,
                   source_location)
             .IsAllowed(),
        "frame-src");
    check_violation(0, blocked_url, "http://a.com/login", 10u, 20u,
                    "Framing 'http://a.com/login?password=1234' violates the "
                    "following Content Security Policy directive: "
                    "\"frame-src a.com/iframe\". The request has been "
                    "blocked.\n");
    Check(!IsAllowed(context, policies, CSPDirectiveName::kFormAction,
                     blocked_url, original_url,
                     CSPContext::CheckCSPDisposition::kCheckAllCsp,
                     source_location)
               .IsAllowed(),
          "form-action");
    check_violation(1, original_url, "http://a.com/login", 10u, 20u,
                    "Sending form data to 'http://b.com/login?password=1234' "
                    "violates the following Content Security Policy "
                    "directive: \"form-action a.com/form\". The request has "
                    "been blocked.\n");
    context.set_sanitize_data_for_use_in_csp_violation(true);
    Check(
        !IsAllowed(context, policies, CSPDirectiveName::kFrameSrc, blocked_url,
                   original_url, CSPContext::CheckCSPDisposition::kCheckAllCsp,
                   source_location)
             .IsAllowed(),
        "frame-src sanitized");
    check_violation(2, "http://a.com/", "http://a.com/", 0u, 0u,
                    "Framing 'http://a.com/' violates the following Content "
                    "Security Policy directive: \"frame-src a.com/iframe\". "
                    "The request has been blocked.\n");
  }
  {
    Trace t("MultipleInfringement");
    CSPContextTest context;
    std::vector<ContentSecurityPolicy> policies;
    for (const char* host : {"a.com", "b.com", "c.com"}) {
      policies.push_back(BuildPolicy(CSPDirectiveName::kFrameSrc,
                                     {BuildCSPSource("", host)}, self_source));
    }
    Check(!IsAllowed(context, policies, CSPDirectiveName::kFrameSrc,
                     "http://c.com", "http://c.com")
               .IsAllowed(),
          "blocked");
    CheckEq(context.violations().size(), 2u, "violations");
    if (context.violations().size() == 2) {
      CheckEq(context.violations()[0].console_message,
              "Framing 'http://c.com/' violates the following Content Security "
              "Policy directive: \"frame-src a.com\". The request has been "
              "blocked.\n",
              "a.com");
      CheckEq(context.violations()[1].console_message,
              "Framing 'http://c.com/' violates the following Content Security "
              "Policy directive: \"frame-src b.com\". The request has been "
              "blocked.\n",
              "b.com");
    }
  }
  {
    Trace t("CheckCSPDisposition");
    CSPContextTest context;
    std::vector<ContentSecurityPolicy> policies;
    policies.push_back(BuildPolicy(CSPDirectiveName::kFrameSrc,
                                   {BuildCSPSource("", "example.com")},
                                   self_source));
    policies.push_back(BuildPolicy(CSPDirectiveName::kDefaultSrc,
                                   {BuildCSPSource("", "example.com")},
                                   self_source));
    policies[1].header.type = ContentSecurityPolicyType::kReport;
    constexpr std::string_view kMessageA =
        "Framing 'https://not-example.com/' violates the following Content "
        "Security Policy directive: \"frame-src example.com\". The request has "
        "been blocked.\n";
    constexpr std::string_view kMessageB =
        "Framing 'https://not-example.com/' violates the following report-only "
        "Content Security Policy directive: \"default-src example.com\". The "
        "violation has been logged, but no further action has been taken. Note "
        "that 'frame-src' was not explicitly set, so 'default-src' is used as "
        "a fallback.\n";
    const char* url = "https://not-example.com";
    Check(!IsAllowed(context, policies, CSPDirectiveName::kFrameSrc, url, url)
               .IsAllowed(),
          "all");
    CheckEq(context.violations().size(), 2u, "all violations");
    if (context.violations().size() == 2) {
      CheckEq(context.violations()[0].console_message, kMessageA, "all a");
      CheckEq(context.violations()[1].console_message, kMessageB, "all b");
    }
    context.ClearViolations();
    Check(IsAllowed(context, policies, CSPDirectiveName::kFrameSrc, url, url,
                    CSPContext::CheckCSPDisposition::kCheckReportOnlyCsp)
              .IsAllowed(),
          "report-only");
    CheckEq(context.violations().size(), 1u, "report-only violations");
    if (!context.violations().empty()) {
      CheckEq(context.violations()[0].console_message, kMessageB,
              "report-only message");
    }
    context.ClearViolations();
    Check(!IsAllowed(context, policies, CSPDirectiveName::kFrameSrc, url, url,
                     CSPContext::CheckCSPDisposition::kCheckEnforcedCsp)
               .IsAllowed(),
          "enforced");
    CheckEq(context.violations().size(), 1u, "enforced violations");
    if (!context.violations().empty()) {
      CheckEq(context.violations()[0].console_message, kMessageA,
              "enforced message");
    }
  }
  {
    Trace t("BlockedDespiteWildcard");
    CSPContextTest context;
    const std::vector<ContentSecurityPolicy> policies =
        ParseMeta("frame-src *");
    Check(!IsAllowed(context, policies, CSPDirectiveName::kFrameSrc,
                     "data:text/html,<html></html>", "")
               .IsAllowed(),
          "data blocked");
    CheckEq(context.violations().size(), 1u, "violations");
    if (!context.violations().empty()) {
      CheckEq(context.violations()[0].console_message,
              "Framing 'data:text/html,<html></html>' violates the following "
              "Content Security Policy directive: \"frame-src *\". The request "
              "has been blocked. Note that '*' matches only URLs with network "
              "schemes ('http', 'https', 'ws', 'wss'), or URLs whose scheme "
              "matches `self`'s scheme. The scheme 'data:' must be added "
              "explicitly.\n",
              "message");
    }
  }
}

int RunAll() {
  ParseFrameAncestors();
  ParseDirectives();
  VerticalTabIsNotAsciiWhitespace();
  ParseRemovedDirectives();
  ParseRequireTrustedTypesFor();
  ParseTrustedTypes();
  ParseBlockAllMixedContent();
  ParseReportEndpoint();
  ParseStoresSelfOrigin();
  UpgradeInsecureRequests();
  ReportViolations();
  AllowedWhenBypassingCSP();
  ParseSandbox();
  ParseSerializedSourceList();
  ParseHash();
  ParseInlineSpeculationRules();
  InvalidPolicies();
  SourceTests(CSPSourceContext::kContentSecurityPolicy);
  SourceTests(CSPSourceContext::kPermissionsPolicy);
  SourceListTests();
  ContextTests();
  if (g_failures) {
    Report(base::StrCat({base::NumberToString(g_failures), " of ",
                         base::NumberToString(g_checks), " checks failed\n"}));
    return 1;
  }
  Report(base::StrCat(
      {"all ", base::NumberToString(g_checks), " checks passed\n"}));
  return 0;
}

}  // namespace
}  // namespace mitto::network

int main() {
  return mitto::network::RunAll();
}
