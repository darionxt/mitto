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

#include <optional>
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

// The intersection of two sources, or none, for CSP Embedded Enforcement. Each
// has a scheme, its origin's where its expression had none.
// https://w3c.github.io/webappsec-cspee/#intersection-source-expressions
std::optional<CSPSource> CSPSourcesIntersect(const CSPSource& source_a,
                                             const CSPSource& source_b);

// Whether `source_a` subsumes `source_b`, each with a scheme as above.
// https://w3c.github.io/webappsec-cspee/#subsume-source-expressions
bool CSPSourceSubsumes(const CSPSource& source_a, const CSPSource& source_b);

// The source as a policy writes it.
std::string ToString(const CSPSource& source);

}  // namespace mitto::network

#endif  // MITTO_CSP_SOURCE_H_
