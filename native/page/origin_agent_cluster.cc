// Copyright 2012 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/origin_agent_cluster.h"

#include "base/strings/strcat.h"

namespace mitto {

OriginAgentClusters::OriginAgentClusters() = default;

OriginAgentClusters::~OriginAgentClusters() = default;

namespace {

// What a response asks for: an origin-keyed agent cluster, in a process of its
// own, as IsProcessIsolationForOriginAgentClusterEnabled() has it, a site-keyed
// one, or the default isolation, CreateForDefaultIsolation(): origin-keyed, as
// kOriginAgentClusterDefaultEnabled has it, in its site's process, as
// kOriginKeyedProcessesByDefault has it.
OriginAgentClusterIsolation Asked(OriginAgentClusterValue requested) {
  switch (requested) {
    case OriginAgentClusterValue::kTrue:
      return {.origin_keyed = true, .origin_keyed_process = true};
    case OriginAgentClusterValue::kFalse:
      return {};
    case OriginAgentClusterValue::kAbsent:
      return {.origin_keyed = true};
  }
}

}  // namespace

bool OriginAgentClusters::RecordRequest(const url::Origin& origin) {
  if (!requested_.insert(origin).second) {
    return false;
  }
  for (const auto& [browsing_instance, origins] : committed_) {
    if (origins.contains(origin)) {
      RegisterDefault(browsing_instance, origin);
    }
  }
  return true;
}

void OriginAgentClusters::RegisterResponse(uint64_t browsing_instance,
                                           const url::Origin& origin,
                                           OriginAgentClusterValue requested) {
  if (requested != OriginAgentClusterValue::kAbsent) {
    isolations_.try_emplace({browsing_instance, origin}, Asked(requested));
  } else if (requested_.contains(origin)) {
    RegisterDefault(browsing_instance, origin);
  }
}

void OriginAgentClusters::RegisterDefault(uint64_t browsing_instance,
                                          const url::Origin& origin) {
  isolations_.try_emplace({browsing_instance, origin},
                          Asked(OriginAgentClusterValue::kAbsent));
}

OriginAgentClusterIsolation OriginAgentClusters::Determine(
    uint64_t browsing_instance,
    const url::Origin& origin,
    OriginAgentClusterValue requested) const {
  const auto found = isolations_.find({browsing_instance, origin});
  return found != isolations_.end() ? found->second : Asked(requested);
}

void OriginAgentClusters::NoteCommitted(uint64_t browsing_instance,
                                        const url::Origin& origin) {
  committed_[browsing_instance].insert(origin);
}

void OriginAgentClusters::KeepOnly(const std::set<uint64_t>& live) {
  std::erase_if(committed_, [&live](const auto& entry) {
    return !live.contains(entry.first);
  });
  std::erase_if(isolations_, [&live](const auto& entry) {
    return !live.contains(entry.first.first);
  });
}

std::optional<std::string> OriginAgentClusterWarning(
    const GURL& url,
    OriginAgentClusterValue requested,
    bool origin_keyed) {
  const std::string origin = url::Origin::Create(url).Serialize();
  if (requested == OriginAgentClusterValue::kTrue && !origin_keyed) {
    return base::StrCat(
        {"The page requested an origin-keyed agent cluster using the "
         "Origin-Agent-Cluster header, but could not be origin-keyed since the "
         "origin '",
         origin,
         "' had previously been placed in a site-keyed agent cluster. Update "
         "your headers to uniformly request origin-keying for all pages on the "
         "origin."});
  }
  if (requested == OriginAgentClusterValue::kFalse && origin_keyed) {
    return base::StrCat(
        {"The page did not request an origin-keyed agent cluster, but was put "
         "in one anyway because the origin '",
         origin,
         "' had previously been placed in an origin-keyed agent cluster. "
         "Update your headers to uniformly request origin-keying for all pages "
         "on the origin."});
  }
  return std::nullopt;
}

}  // namespace mitto
