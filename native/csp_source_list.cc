// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: services/network/public/cpp/content_security_policy/csp_source_list.cc

#include "mitto/csp_source_list.h"

#include <algorithm>
#include <string>

#include "mitto/csp_source.h"
#include "url/url_constants.h"

namespace mitto::network {

namespace {

bool AllowFromSources(const GURL& url,
                      const std::vector<CSPSource>& sources,
                      const CSPSource& self_source,
                      bool has_followed_redirect) {
  return std::ranges::any_of(sources, [&](const CSPSource& source) {
    return CheckCSPSource(source, url, self_source,
                          CSPSourceContext::kContentSecurityPolicy,
                          has_followed_redirect);
  });
}

}  // namespace

CSPCheckResult CheckCSPSourceList(const CSPSourceList& source_list,
                                  const GURL& url,
                                  const CSPSource& self_source,
                                  bool has_followed_redirect) {
  // * matches the network schemes and the scheme of the protected resource.
  // Others, custom ones too, have to be listed.
  // https://w3c.github.io/webappsec-csp/#match-url-to-source-expression
  if (source_list.allow_star) {
    if (url.SchemeIsHTTPOrHTTPS()) {
      return CSPCheckResult::Allowed();
    }
    if (!self_source.scheme.empty() && url.SchemeIs(self_source.scheme)) {
      return CSPCheckResult::Allowed();
    }
  }

  if (source_list.allow_self &&
      CheckCSPSource(self_source, url, self_source,
                     CSPSourceContext::kContentSecurityPolicy,
                     has_followed_redirect)) {
    return CSPCheckResult::Allowed();
  }

  if (AllowFromSources(url, source_list.sources, self_source,
                       has_followed_redirect)) {
    return CSPCheckResult::Allowed();
  }

  if (source_list.allow_star) {
    if (url.SchemeIsWSOrWSS()) {
      return CSPCheckResult::AllowedOnlyIfWildcardMatchesWs();
    }
    if (url.SchemeIs("ftp")) {
      return CSPCheckResult::Blocked();
    }
  }

  return CSPCheckResult::Blocked();
}

std::string ToString(const CSPSourceList& source_list) {
  const bool is_none = !source_list.allow_self && !source_list.allow_star &&
                       source_list.sources.empty();
  if (is_none) {
    return "'none'";
  }
  if (source_list.allow_star) {
    return "*";
  }

  std::string text;
  if (source_list.allow_self) {
    text = "'self'";
  }
  for (const CSPSource& source : source_list.sources) {
    if (!text.empty()) {
      text += " ";
    }
    text += ToString(source);
  }
  return text;
}

}  // namespace mitto::network
