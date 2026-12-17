// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/measure_cache.h"

#include "mitto/layout/block_node.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

MeasureCache::MeasureCache() = default;

void MeasureCache::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(cache_);
}

const LayoutResult* MeasureCache::Find(
    const BlockNode& node,
    const ConstraintSpace& new_space,
    std::optional<FragmentGeometry>* fragment_geometry) {
  for (size_t i = cache_.size(); i-- > 0;) {
    const LayoutResult* const result = cache_[i].Get();
    if (CalculateSizeBasedLayoutCacheStatus(
            node, /*break_token=*/nullptr, *result, new_space,
            fragment_geometry) != LayoutCacheStatus::kHit) {
      continue;
    }
    // Shift this result to the back of the cache.
    if (i + 1 != cache_.size()) {
      cache_.EraseAt(i);
      cache_.push_back(result);
    }
    return result;
  }
  return nullptr;
}

void MeasureCache::Add(const LayoutResult* result) {
  if (cache_.size() == kMaxCacheEntries) {
    cache_.EraseAt(0);
  }
  cache_.push_back(result);
}

void MeasureCache::Clear() {
  cache_.clear();
}

void MeasureCache::LayoutObjectWillBeDestroyed() {
  for (const auto& entry : cache_) {
    entry->GetPhysicalFragment().LayoutObjectWillBeDestroyed();
  }
}

void MeasureCache::SetFragmentChildrenInvalid(const LayoutResult* except) {
  for (const auto& entry : cache_) {
    if (entry.Get() != except) {
      To<PhysicalBoxFragment>(entry->GetPhysicalFragment())
          .SetChildrenInvalid();
    }
  }
}

}  // namespace mitto
