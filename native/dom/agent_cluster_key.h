// Copyright 2024 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What keys an agent cluster in a Page, as Blink's agent cluster IDs and
// Chrome's AgentClusterKey do.
//
// Upstream: content/browser/agent_cluster_key.h
// Upstream: third_party/blink/renderer/core/execution_context/agent_cluster_key.h

#ifndef MITTO_DOM_AGENT_CLUSTER_KEY_H_
#define MITTO_DOM_AGENT_CLUSTER_KEY_H_

#include "url/origin.h"

namespace mitto {

// An origin, for an origin-keyed agent cluster, or a site, for a site-keyed
// one, as Chrome's browser commits a document with
// AgentClusterKey::CreateAgentClusterKeyForNavigationCommit(), and whether
// Document-Isolation-Policy isolates it, which gives it a
// CrossOriginIsolationKey of that origin and keeps it apart from the agent
// cluster of the same origin without one. One that isolates with
// "isolate-and-require-corp" and one with "isolate-and-credentialless" share
// it, as the key compares neither.
struct AgentClusterKey {
  bool operator==(const AgentClusterKey&) const = default;

  // The origin, or for a site-keyed agent cluster its site's, the scheme and
  // the registrable domain, or the host where there is none, as the site URL
  // that SiteInfo gives.
  url::Origin origin;
  bool origin_keyed = true;
  bool isolated_by_document_policy = false;
};

// The key of an agent cluster of `origin`: keyed by the origin where
// `origin_keyed`, which an opaque origin always is, or else by its site.
AgentClusterKey AgentClusterKeyFor(const url::Origin& origin,
                                   bool origin_keyed,
                                   bool isolated_by_document_policy);

}  // namespace mitto

#endif  // MITTO_DOM_AGENT_CLUSTER_KEY_H_
