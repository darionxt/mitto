// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Whether a source expression of a Content-Security-Policy matches a URL, as
// Chrome's network service matches it.
//
// Upstream: services/network/public/cpp/content_security_policy/csp_source.h

#ifndef MITTO_CSP_SOURCE_H_
#define MITTO_CSP_SOURCE_H_

#include <string>

#include "mitto/content_security_policy.h"
#include "url/gurl.h"

namespace mitto::network {

enum class CSPSourceContext {
  // A Content-Security-Policy's.
  kContentSecurityPolicy,
  // A permissions policy's, where an https: URL does not match an http:
  // source, nor port 443 a source of port 80.
  kPermissionsPolicy,
};

// Whether the source has a scheme and no host, such as https:.
bool CSPSourceIsSchemeOnly(const CSPSource& source);

// Whether `url` matches `source`, `self_source` standing for 'self' and for
// the scheme of a source that has none. After a redirect, a source's path
// matches any.
bool CheckCSPSource(const CSPSource& source,
                    const GURL& url,
                    const CSPSource& self_source,
                    CSPSourceContext context,
                    bool has_followed_redirect);

// The source as a policy writes it.
std::string ToString(const CSPSource& source);

}  // namespace mitto::network

#endif  // MITTO_CSP_SOURCE_H_
