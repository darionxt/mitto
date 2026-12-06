// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Whether a directive's source list allows a URL, as Chrome's network service
// has it.
//
// Upstream: services/network/public/cpp/content_security_policy/csp_source_list.h

#ifndef MITTO_CSP_SOURCE_LIST_H_
#define MITTO_CSP_SOURCE_LIST_H_

#include <string>
#include <vector>

#include "mitto/content_security_policy.h"
#include "url/gurl.h"

namespace mitto::network {

// Whether `source_list` allows `url`, `self_source` standing for 'self'.
CSPCheckResult CheckCSPSourceList(const CSPSourceList& source_list,
                                  const GURL& url,
                                  const CSPSource& self_source,
                                  bool has_followed_redirect);

// Whether `source_list_a` subsumes `source_list_b`, the lists that a
// response's policies give `directive`, `origin_b` standing for their 'self',
// as CSP Embedded Enforcement asks. None in `source_list_b` subsumes nothing.
// https://w3c.github.io/webappsec-cspee/#subsume-source-list
bool CSPSourceListSubsumes(
    const CSPSourceList& source_list_a,
    const std::vector<const CSPSourceList*>& source_list_b,
    CSPDirectiveName directive,
    const CSPSource* origin_b);

// The list as a violation names it: its * or 'self' and sources, or 'none'.
std::string ToString(const CSPSourceList& source_list);

}  // namespace mitto::network

#endif  // MITTO_CSP_SOURCE_LIST_H_
