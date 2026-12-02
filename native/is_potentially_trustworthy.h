// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Whether an origin or a URL is potentially trustworthy, as Chrome decides it,
// which the library and the Page share without linking the rest of //net.
// Chrome's allowlist of origins that a flag makes trustworthy is empty, as no
// Chrome that a Session stands for has the flag.
//
// Upstream: net/base/is_potentially_trustworthy.h

#ifndef MITTO_IS_POTENTIALLY_TRUSTWORTHY_H_
#define MITTO_IS_POTENTIALLY_TRUSTWORTHY_H_

#include <string_view>

#include "url/gurl.h"
#include "url/origin.h"

namespace mitto::network {

// https://w3c.github.io/webappsec-secure-contexts/#is-origin-trustworthy
bool IsOriginPotentiallyTrustworthy(const url::Origin& origin);

// https://w3c.github.io/webappsec-secure-contexts/#potentially-trustworthy-url
bool IsUrlPotentiallyTrustworthy(const GURL& url);

// Whether a scheme is a secure or a local one.
bool IsSchemeConsideredAuthenticated(std::string_view scheme);

}  // namespace mitto::network

#endif  // MITTO_IS_POTENTIALLY_TRUSTWORTHY_H_
