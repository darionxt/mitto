// Copyright 2024 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/agent_cluster_key.h"

#include <string>

#include "base/strings/strcat.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/scheme_host_port.h"

namespace mitto {

AgentClusterKey AgentClusterKeyFor(const url::Origin& origin,
                                   bool origin_keyed,
                                   bool isolated_by_document_policy) {
  if (origin_keyed || origin.opaque()) {
    return {origin, /*origin_keyed=*/true, isolated_by_document_policy};
  }
  // SiteInfo::GetSiteForOrigin(): the scheme and the registrable domain, or
  // the host where it has none, such as an IP address, without the port.
  const url::SchemeHostPort& tuple = origin.GetTupleOrPrecursorTupleIfOpaque();
  std::string site = net::registry_controlled_domains::GetDomainAndRegistry(
      tuple.host(),
      net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  if (site.empty()) {
    site = tuple.host();
  }
  return {
      url::Origin::Create(GURL(base::StrCat({tuple.scheme(), "://", site}))),
      /*origin_keyed=*/false, isolated_by_document_policy};
}

}  // namespace mitto
