// Copyright 2012 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What Chrome's browser decides of a document's agent cluster from what the
// Origin-Agent-Cluster header of its response asks for, which the Session
// parses: keyed by its origin or by its site, and whether in a process of its
// origin's own, as the first document of an origin in a browsing instance
// fixes it for the later ones there.
//
// Upstream: content/browser/security/cpsp/child_process_security_policy_impl.cc
// Upstream: content/browser/renderer_host/navigation_request.cc

#ifndef MITTO_PAGE_ORIGIN_AGENT_CLUSTER_H_
#define MITTO_PAGE_ORIGIN_AGENT_CLUSTER_H_

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

// OriginAgentClusterIsolationState: whether an origin's agent cluster is keyed
// by the origin, and whether its documents then have a process of its own,
// which only a request for one gives it.
struct OriginAgentClusterIsolation {
  bool operator==(const OriginAgentClusterIsolation&) const = default;

  bool origin_keyed = false;
  bool origin_keyed_process = false;
};

// What ChildProcessSecurityPolicyImpl keeps of a Page's browsing instances:
// the isolation of each origin in each browsing instance once one of its
// documents asked for one, or was there as one of its documents first asked,
// and the origins that ever asked. Chrome keeps the latter for a profile: a
// Known Gap, as each Page keeps its own. Each origin that it takes is one that
// may ask, as IsValidOriginForOriginAgentClusterOptIn() has it.
class OriginAgentClusters {
 public:
  OriginAgentClusters();
  OriginAgentClusters(const OriginAgentClusters&) = delete;
  OriginAgentClusters& operator=(const OriginAgentClusters&) = delete;
  ~OriginAgentClusters();

  // RecordOriginAgentClusterRequestIfNew(), as
  // NavigationRequest::CheckForIsolationOptIn() records that a response of
  // `origin` asks for either: whether it is the first time. The first time,
  // each browsing instance where a document of the origin committed before
  // keeps the default isolation for it, as
  // RegisterExistingOriginAsHavingDefaultIsolation() walks the session
  // history, where Chrome keeps the entry of a frame that went too, and the
  // caller registers its frames whose document's opaque origin has it as its
  // precursor, as that walk of the frames compares precursors, and those
  // whose navigation has reached a response of it that has yet to commit.
  // Known Gap: a document whose entry Chrome let go of still counts.
  bool RecordRequest(const url::Origin& origin);
  // AddOriginAgentClusterStateIfNecessary() and
  // RecordDefaultOriginAgentClusterOriginIfNew(), as a response of `origin`,
  // its URL's, whatever sandbox its document gets, starts in
  // `browsing_instance` asking for `requested`: the origin keeps there what a
  // response of it asked for first, or the default isolation, if it ever
  // asked, for one that asks for nothing.
  void RegisterResponse(uint64_t browsing_instance,
                        const url::Origin& origin,
                        OriginAgentClusterValue requested);
  // RegisterAsDefaultOriginIsolation(), of a walk: `origin` keeps the default
  // isolation in `browsing_instance`, unless it has one there.
  void RegisterDefault(uint64_t browsing_instance, const url::Origin& origin);
  // DetermineOriginAgentClusterIsolation(): the isolation of a document of
  // `origin` in `browsing_instance` that asked for `requested`: the one that
  // its origin has there, or else the one that it asked for.
  OriginAgentClusterIsolation Determine(
      uint64_t browsing_instance,
      const url::Origin& origin,
      OriginAgentClusterValue requested) const;
  // A document of `origin` committed in `browsing_instance`, whose entry the
  // session history then holds.
  void NoteCommitted(uint64_t browsing_instance, const url::Origin& origin);
  // What the browsing instances that `live` does not hold kept goes, as
  // Chrome's goes with its BrowsingInstance.
  void KeepOnly(const std::set<uint64_t>& live);

 private:
  std::set<url::Origin> requested_;
  std::map<std::pair<uint64_t, url::Origin>, OriginAgentClusterIsolation>
      isolations_;
  // The origins of the documents that committed in each browsing instance.
  std::map<uint64_t, std::set<url::Origin>> committed_;
};

// The console's warning of NavigationRequest::
// ProcessOriginAgentClusterEndResult() for a document at `url` that asked for
// `requested` and got an agent cluster that `origin_keyed` says, where the two
// differ.
std::optional<std::string> OriginAgentClusterWarning(
    const GURL& url,
    OriginAgentClusterValue requested,
    bool origin_keyed);

}  // namespace mitto

#endif  // MITTO_PAGE_ORIGIN_AGENT_CLUSTER_H_
