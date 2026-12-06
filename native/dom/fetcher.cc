#include "mitto/dom/fetcher.h"

#include <algorithm>
#include <utility>

#include "base/notreached.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/window.h"
#include "mitto/dom/worker_global_scope.h"
#include "mitto/header_rules.h"
#include "mitto/url_user_info.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace mitto {

std::optional<FetchPriority> ComputeFetchPriority(bool lazy,
                                                  FetchPriorityHint hint,
                                                  bool render_blocking) {
  FetchPriority priority = lazy ? FetchPriority::kLow : FetchPriority::kHigh;
  switch (hint) {
    case FetchPriorityHint::kAuto:
      break;
    case FetchPriorityHint::kHigh:
      priority = std::max(priority, FetchPriority::kHigh);
      break;
    case FetchPriorityHint::kLow:
      priority = std::min(priority, FetchPriority::kLow);
      break;
  }
  if (render_blocking) {
    priority = std::max(priority, FetchPriority::kHigh);
  }
  if (priority == FetchPriority::kHigh) {
    return std::nullopt;
  }
  return priority;
}

FetchPriorityHint FetchPriorityHintFromAttribute(std::u16string_view value) {
  if (base::EqualsCaseInsensitiveASCII(value, u"high")) {
    return FetchPriorityHint::kHigh;
  }
  if (base::EqualsCaseInsensitiveASCII(value, u"low")) {
    return FetchPriorityHint::kLow;
  }
  return FetchPriorityHint::kAuto;
}

FetchReferrerPolicy FetchReferrerPolicyFromString(std::u16string_view value) {
  static constexpr std::pair<std::u16string_view, FetchReferrerPolicy>
      kPolicies[] = {
          {u"no-referrer", FetchReferrerPolicy::kNoReferrer},
          {u"no-referrer-when-downgrade",
           FetchReferrerPolicy::kNoReferrerWhenDowngrade},
          {u"origin", FetchReferrerPolicy::kOrigin},
          {u"origin-when-cross-origin",
           FetchReferrerPolicy::kOriginWhenCrossOrigin},
          {u"same-origin", FetchReferrerPolicy::kSameOrigin},
          {u"strict-origin", FetchReferrerPolicy::kStrictOrigin},
          {u"strict-origin-when-cross-origin",
           FetchReferrerPolicy::kStrictOriginWhenCrossOrigin},
          {u"unsafe-url", FetchReferrerPolicy::kUnsafeUrl},
      };
  for (const auto& [name, policy] : kPolicies) {
    if (base::EqualsCaseInsensitiveASCII(value, name)) {
      return policy;
    }
  }
  return FetchReferrerPolicy::kDefault;
}

bool IsContentTypeOptionsNosniff(std::string_view headers) {
  const std::string field = HeaderField(headers, "x-content-type-options");
  const std::string_view first = std::string_view(field).substr(
      0, std::min(field.find(','), field.size()));
  return base::EqualsCaseInsensitiveASCII(
      base::TrimString(first, " \t", base::TRIM_ALL), "nosniff");
}

FetchReferrerPolicy FetchReferrerPolicyFromHeaderValue(std::string_view value) {
  FetchReferrerPolicy policy = FetchReferrerPolicy::kDefault;
  for (const std::string_view token : base::SplitStringPiece(
           value, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL)) {
    const FetchReferrerPolicy named =
        FetchReferrerPolicyFromString(base::UTF8ToUTF16(token));
    if (named != FetchReferrerPolicy::kDefault) {
      policy = named;
    } else if (!std::ranges::all_of(token, [](char c) {
                 return base::IsAsciiAlpha(c) || c == '-';
               })) {
      return FetchReferrerPolicy::kDefault;
    }
  }
  return policy;
}

FetchReferrerPolicy FetchReferrerPolicyFromStringWithLegacyKeywords(
    std::u16string_view value) {
  if (base::EqualsCaseInsensitiveASCII(value, u"never") ||
      base::EqualsCaseInsensitiveASCII(value, u"none")) {
    return FetchReferrerPolicy::kNoReferrer;
  }
  if (base::EqualsCaseInsensitiveASCII(value, u"always")) {
    return FetchReferrerPolicy::kUnsafeUrl;
  }
  if (base::EqualsCaseInsensitiveASCII(value, u"origin-when-crossorigin")) {
    return FetchReferrerPolicy::kOriginWhenCrossOrigin;
  }
  // The default policy of Chrome's network service.
  if (base::EqualsCaseInsensitiveASCII(value, u"default")) {
    return FetchReferrerPolicy::kStrictOriginWhenCrossOrigin;
  }
  return FetchReferrerPolicyFromString(value);
}

GURL GenerateReferrer(FetchReferrerPolicy policy,
                      const GURL& url,
                      const GURL& referrer) {
  if (!referrer.is_valid()) {
    return GURL();
  }
  // Its origin, with no path or query, and the whole URL, but for one longer
  // than 4096 characters, which gives its origin.
  const GURL origin = referrer.DeprecatedGetOriginAsURL();
  const GURL& full = referrer.spec().size() > 4096 ? origin : referrer;
  const bool same_origin = url::Origin::Create(full).IsSameOriginWith(url);
  // SecurityPolicy::ShouldHideReferrer(): an HTTPS referrer goes only to an
  // HTTPS URL.
  const bool hide =
      full.SchemeIs(url::kHttpsScheme) && !url.SchemeIs(url::kHttpsScheme);
  switch (policy) {
    case FetchReferrerPolicy::kNoReferrer:
      return GURL();
    case FetchReferrerPolicy::kUnsafeUrl:
      return full;
    case FetchReferrerPolicy::kOrigin:
      return origin;
    case FetchReferrerPolicy::kOriginWhenCrossOrigin:
      return same_origin ? full : origin;
    case FetchReferrerPolicy::kSameOrigin:
      return same_origin ? full : GURL();
    case FetchReferrerPolicy::kStrictOrigin:
      return hide ? GURL() : origin;
    case FetchReferrerPolicy::kDefault:
    case FetchReferrerPolicy::kStrictOriginWhenCrossOrigin:
      if (!same_origin) {
        return hide ? GURL() : origin;
      }
      break;
    case FetchReferrerPolicy::kNoReferrerWhenDowngrade:
      break;
  }
  return hide ? GURL() : full;
}

CrossOriginAttribute CrossOriginAttributeFromValue(
    const std::optional<std::u16string>& value) {
  if (!value) {
    return CrossOriginAttribute::kNotSet;
  }
  return base::EqualsCaseInsensitiveASCII(*value, u"use-credentials")
             ? CrossOriginAttribute::kUseCredentials
             : CrossOriginAttribute::kAnonymous;
}

ContentSecurityPolicy::RequestContext RequestContextOf(
    const FetchRequestData& data) {
  using RequestContext = ContentSecurityPolicy::RequestContext;
  if (data.is_beacon) {
    return RequestContext::kBeacon;
  }
  if (data.is_ping) {
    return RequestContext::kPing;
  }
  if (data.image_set) {
    return RequestContext::kImageSet;
  }
  return RequestContextOf(data.destination);
}

ContentSecurityPolicy::RequestContext RequestContextOf(
    FetchDestination destination) {
  using RequestContext = ContentSecurityPolicy::RequestContext;
  switch (destination) {
    case FetchDestination::kEmpty:
      return RequestContext::kFetch;
    case FetchDestination::kScript:
      return RequestContext::kScript;
    case FetchDestination::kImage:
      return RequestContext::kImage;
    case FetchDestination::kJson:
      return RequestContext::kJson;
    case FetchDestination::kStyle:
      return RequestContext::kStyle;
    case FetchDestination::kFont:
      return RequestContext::kFont;
    case FetchDestination::kText:
      return RequestContext::kText;
    case FetchDestination::kWorker:
      return RequestContext::kWorker;
    case FetchDestination::kFavicon:
      return RequestContext::kFavicon;
    case FetchDestination::kPrefetch:
      return RequestContext::kPrefetch;
    case FetchDestination::kXhr:
      return RequestContext::kXmlHttpRequest;
    case FetchDestination::kXslt:
      return RequestContext::kXslt;
    case FetchDestination::kEventSource:
      return RequestContext::kEventSource;
  }
  NOTREACHED();
}

FetchRedirectChecks::FetchRedirectChecks() = default;
FetchRedirectChecks::FetchRedirectChecks(FetchRedirectChecks&&) = default;
FetchRedirectChecks& FetchRedirectChecks::operator=(FetchRedirectChecks&&) =
    default;
FetchRedirectChecks::~FetchRedirectChecks() = default;

FetchRedirectChecks RedirectChecksOf(const FetchRequestData& data) {
  FetchRedirectChecks checks;
  checks.request_context = RequestContextOf(data);
  checks.url_before_redirects = GURL(data.url);
  checks.nonce = data.csp_nonce;
  checks.integrity = data.csp_integrity;
  checks.parser_disposition = data.csp_parser_disposition;
  checks.outside_settings = data.csp_outside_settings;
  checks.keepalive = data.keepalive;
  return checks;
}

bool AllowsRedirect(ExecutionContext& context,
                    const FetchRedirectChecks& checks,
                    const GURL& new_url,
                    bool insecure_scheme_was_upgraded,
                    bool unused_preload) {
  // Don't send security violation reports for unused preloads.
  const RequestCSPOptions options{
      .nonce = checks.nonce,
      .integrity_metadata = &checks.integrity,
      .parser_disposition = checks.parser_disposition,
      .reporting =
          unused_preload
              ? ContentSecurityPolicy::ReportingDisposition::kSuppressReporting
              : ContentSecurityPolicy::ReportingDisposition::kReport,
      .url_before_redirects = &checks.url_before_redirects,
      .redirect_status =
          ContentSecurityPolicy::RedirectStatus::kFollowedRedirect};
  // A module worker's top-level graph is held to its creator's policies, the
  // outside settings' (WorkerFetchContext of CreateOutsideSettingsFetcher()).
  ContentSecurityPolicy* const csp =
      checks.outside_settings && !context.IsWindow()
          ? static_cast<WorkerGlobalScope&>(context)
                .OutsideContentSecurityPolicy()
          : context.GetContentSecurityPolicy();
  // The network stack might have upgraded to https an http URL. Report-only
  // CSP must be checked with the url prior to that upgrade.
  GURL new_url_prior_upgrade = new_url;
  if (insecure_scheme_was_upgraded && new_url.SchemeIs(url::kHttpsScheme)) {
    GURL::Replacements replacements;
    replacements.SetSchemeStr(url::kHttpScheme);
    new_url_prior_upgrade = new_url.ReplaceComponents(replacements);
  }
  // CanRequest() checks only enforced CSP, so check report-only here to
  // ensure that violations are sent.
  ExecutionContext::CheckCSPForRequest(csp, checks.request_context,
                                       new_url_prior_upgrade, options);
  if (!ExecutionContext::AllowedByEnforcedCSP(csp, checks.request_context,
                                              new_url, options)) {
    return false;
  }
  // Then CanRequest() blocks a URL with a user or a password, which the
  // Session ends once the Page lets the redirect go, before mixed content,
  // which then says nothing of it, but not an XMLHttpRequest's, which
  // ShouldBlockFetchAsCredentialedSubresource() leaves to the CORS check. A
  // module worker's top-level graph is held to its creator's URL.
  bool credentialed = false;
  if (checks.request_context !=
      ContentSecurityPolicy::RequestContext::kXmlHttpRequest) {
    if (checks.outside_settings && !context.IsWindow()) {
      const WorkerGlobalScope& worker =
          static_cast<WorkerGlobalScope&>(context);
      credentialed = IsBlockedCredentialedSubresource(
          new_url, UserInfoOf(worker.OutsideUrl()), worker.OutsideOrigin());
    } else {
      credentialed = context.BlocksCredentialedSubresource(new_url);
    }
  }
  if (!credentialed) {
    return !MixedContentChecker::ShouldBlockFetch(
        context, checks.request_context, checks.url_before_redirects, new_url,
        options.reporting, checks.outside_settings);
  }
  // But the Session follows a window's keepalive request to that URL before
  // it ends it, as Chrome's browser follows it, which holds it first to mixed
  // content without a word (KeepAliveURLLoader::WillFollowRedirect()), as the
  // Session does not yet, so the Page refuses an insecure one itself.
  return !checks.keepalive || !context.IsWindow() ||
         !MixedContentChecker::ShouldBlockFetchKeepAlive(
             static_cast<Window&>(context), new_url);
}

FetchRequestData::FetchRequestData() = default;
FetchRequestData::FetchRequestData(FetchRequestData&&) = default;
FetchRequestData& FetchRequestData::operator=(FetchRequestData&&) = default;
FetchRequestData::~FetchRequestData() = default;

FetchResponseHead::FetchResponseHead() = default;
FetchResponseHead::FetchResponseHead(const FetchResponseHead&) = default;
FetchResponseHead& FetchResponseHead::operator=(const FetchResponseHead&) =
    default;
FetchResponseHead::~FetchResponseHead() = default;

size_t FetchController::BodyRoom() const {
  return 0;
}

bool FetchClient::IsUnusedPreload() const {
  return false;
}

bool FetchClient::EndsAsFrameGoes() const {
  return false;
}

}  // namespace mitto
