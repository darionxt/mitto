// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2001 Dirk Mueller <mueller@kde.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2023 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// 3.  Neither the name of Google, Inc. ("Google") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE AND ITS CONTRIBUTORS "AS IS" AND ANY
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

#include "mitto/dom/fetcher.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/callback_helpers.h"
#include "base/notreached.h"
#include "base/strings/string_number_conversions.h"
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

namespace {

// HttpResponseHeaders::GetContentLength() of the Content-Length `field`: what
// its first value says, or -1.
int64_t ContentLength(std::string_view field) {
  const std::string_view first = base::TrimWhitespaceASCII(
      field.substr(0, field.find(',')), base::TRIM_ALL);
  int64_t length = -1;
  if (first.starts_with('+') || !base::StringToInt64(first, &length)) {
    return -1;
  }
  return std::max<int64_t>(length, -1);
}

// FilterSourceStream::GetContentEncodingTypes(): whether //net decodes a body
// of the Content-Encoding `field`, which it leaves as it is if it does not know
// one of its encodings.
bool IsDecodedBody(std::string_view field) {
  const std::vector<std::string_view> encodings = base::SplitStringPiece(
      field, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  return !encodings.empty() &&
         std::ranges::all_of(encodings, [](std::string_view encoding) {
           return std::ranges::any_of(
               std::to_array<std::string_view>(
                   {"br", "deflate", "gzip", "x-gzip", "zstd"}),
               [&](std::string_view known) {
                 return base::EqualsCaseInsensitiveASCII(encoding, known);
               });
         });
}

}  // namespace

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

int64_t ExpectedContentLength(const FetchResponseHead& head) {
  if (head.expected_length) {
    return static_cast<int64_t>(*head.expected_length);
  }
  return IsDecodedBody(HeaderField(head.headers, "content-encoding"))
             ? -1
             : ContentLength(HeaderField(head.headers, "content-length"));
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
    // WorkletGlobalScope::FetchAndInvokeScript() asks for its modules with a
    // script's context.
    case FetchDestination::kPaintWorklet:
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
    case FetchDestination::kObject:
      return RequestContext::kObject;
    case FetchDestination::kEmbed:
      return RequestContext::kEmbed;
    case FetchDestination::kTrack:
      return RequestContext::kTrack;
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
  checks.csp_of_worklet = data.csp_of_worklet;
  return checks;
}

ContentSecurityPolicy* PoliciesOf(ExecutionContext& context,
                                  const FetchRedirectChecks& checks) {
  if (checks.csp_of_worklet) {
    return checks.csp_of_worklet.Get();
  }
  // A module worker's top-level graph is held to its creator's policies, the
  // outside settings' (WorkerFetchContext of CreateOutsideSettingsFetcher()).
  if (checks.outside_settings && !context.IsWindow()) {
    return static_cast<WorkerGlobalScope&>(context)
        .OutsideContentSecurityPolicy();
  }
  return context.GetContentSecurityPolicy();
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
  ContentSecurityPolicy* const csp = PoliciesOf(context, checks);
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
  if (checks.csp_of_worklet && context.IsWindow()) {
    return credentialed ||
           !MixedContentChecker::ShouldBlockFetchOfWorklet(
               static_cast<Window&>(context), *checks.csp_of_worklet,
               checks.url_before_redirects, new_url);
  }
  return credentialed ||
         !MixedContentChecker::ShouldBlockFetch(
             context, checks.request_context, checks.url_before_redirects,
             new_url, options.reporting, checks.outside_settings);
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

void FetchController::FailAndCancel() {
  Cancel();
}

void FetchController::FinishAndCancel() {
  Cancel();
}

size_t FetchController::BodyRoom() const {
  return 0;
}

FetchClient::FetchClient() = default;

FetchClient::~FetchClient() = default;

bool FetchClient::IsUnusedPreload() const {
  return false;
}

bool FetchClient::EndsAsFrameGoes() const {
  return false;
}

void FetchClient::OnStaleRevalidator(StaleRevalidator revalidator) {
  stale_revalidator_ = std::move(revalidator);
}

void FetchClient::OnStaleRevalidationRequested() {
  if (stale_revalidator_) {
    std::move(stale_revalidator_).Run(base::DoNothing());
  }
}

}  // namespace mitto
