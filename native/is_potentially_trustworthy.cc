// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: net/base/is_potentially_trustworthy.cc

#include "mitto/is_potentially_trustworthy.h"

#include <algorithm>

#include "net/base/url_util.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace mitto::network {

bool IsSchemeConsideredAuthenticated(std::string_view scheme) {
  return std::ranges::contains(url::GetSecureSchemes(), scheme) ||
         std::ranges::contains(url::GetLocalSchemes(), scheme);
}

bool IsOriginPotentiallyTrustworthy(const url::Origin& origin) {
  // 1. An opaque origin is not.
  if (origin.opaque()) {
    return false;
  }
  // 3. https: and wss: are.
  if (GURL::SchemeIsCryptographic(origin.scheme())) {
    return true;
  }
  // 4. and 5. A host of 127.0.0.0/8 or ::1/128, localhost or under .localhost
  // is.
  if (net::IsLocalhost(origin.GetURL())) {
    return true;
  }
  // 6. file: is.
  if (origin.scheme() == url::kFileScheme) {
    return true;
  }
  // 7. A scheme that Chrome considers authenticated is.
  return IsSchemeConsideredAuthenticated(origin.scheme());
}

bool IsUrlPotentiallyTrustworthy(const GURL& url) {
  // 1. about:blank and about:srcdoc are.
  if (url.IsAboutBlank() || url.IsAboutSrcdoc()) {
    return true;
  }
  // 2. data: is.
  if (url.SchemeIs(url::kDataScheme)) {
    return true;
  }
  // 3. Otherwise the URL's origin decides. A blob: or filesystem: URL's
  // origin is the context's that made it. An authenticated scheme counts even
  // where its origin is opaque.
  const url::Origin origin = url::Origin::Create(url);
  if (origin.opaque() && IsSchemeConsideredAuthenticated(url.GetScheme())) {
    return true;
  }
  return IsOriginPotentiallyTrustworthy(origin);
}

}  // namespace mitto::network
