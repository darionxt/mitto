// Feeds any bytes to the Content-Security-Policy parser that the library holds
// a frame's response to and the Page its documents, which a server or a page's
// meta element writes, and holds a few URLs to each policy it makes.
//
// The first byte's lowest bit says whether the rest is a response's header
// lines, or else one header value, whose next bits pick report-only and a
// meta element.

#include "mitto/content_security_policy.h"

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "mitto/csp_source.h"
#include "mitto/csp_source_list.h"
#include "url/gurl.h"

namespace {

using mitto::network::ContentSecurityPolicy;
using mitto::network::CSPDirectiveName;

class Context final : public mitto::network::CSPContext {
 public:
  void ReportContentSecurityPolicyViolation(
      mitto::network::CSPViolation violation) override {
    CHECK(!violation.console_message.empty());
    CHECK(!violation.directive.empty());
  }
};

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size == 0) {
    return 0;
  }
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  const std::string input =
      UNSAFE_BUFFERS(std::string(reinterpret_cast<const char*>(data), size));
  const uint8_t flags = static_cast<uint8_t>(input[0]);
  const std::string_view rest = std::string_view(input).substr(1);
  const GURL url("https://example.com:8443/path/");

  std::vector<ContentSecurityPolicy> policies;
  if (flags & 1) {
    mitto::network::AddContentSecurityPolicyFromHeaders(rest, url, policies);
  } else {
    policies = mitto::network::ParseContentSecurityPolicies(
        rest,
        flags & 2 ? mitto::network::ContentSecurityPolicyType::kReport
                  : mitto::network::ContentSecurityPolicyType::kEnforce,
        flags & 4 ? mitto::network::ContentSecurityPolicySource::kMeta
                  : mitto::network::ContentSecurityPolicySource::kHTTP,
        url);
  }

  Context context;
  const char* const kUrls[] = {
      "https://example.com:8443/path/a",
      "http://example.com/",
      "https://sub.example.org/",
      "ws://example.com/",
      "data:text/plain,x",
      "blob:https://example.com/0",
      "filesystem:https://example.com/f",
  };
  for (const ContentSecurityPolicy& policy : policies) {
    for (const auto& [name, raw] : policy.raw_directives) {
      CHECK_NE(name, CSPDirectiveName::kUnknown);
    }
    for (const auto& [name, list] : policy.directives) {
      CHECK(policy.raw_directives.contains(name));
      CHECK(!mitto::network::ToString(list).empty());
      for (const char* other : kUrls) {
        std::ignore = mitto::network::CheckCSPSourceList(
            list, GURL(other), policy.self_origin, (flags & 8) != 0);
      }
    }
  }
  // Violations are reported only of the directives that Chrome's browser
  // checks, whose messages the parser has: each falls back through the others.
  for (const CSPDirectiveName directive :
       {CSPDirectiveName::kConnectSrc, CSPDirectiveName::kFormAction,
        CSPDirectiveName::kFrameAncestors, CSPDirectiveName::kFrameSrc,
        CSPDirectiveName::kFencedFrameSrc}) {
    for (const char* other : kUrls) {
      std::ignore = context.IsAllowedByCsp(
          policies, directive, GURL(other), url, (flags & 8) != 0,
          mitto::network::SourceLocation(),
          mitto::network::CSPContext::CheckCSPDisposition::kCheckAllCsp);
    }
  }
  for (const char* other : kUrls) {
    GURL upgraded(other);
    mitto::network::UpgradeInsecureRequest(&upgraded);
  }
  return 0;
}
