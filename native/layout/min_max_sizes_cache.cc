// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/min_max_sizes_cache.h"

#include <algorithm>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/layout/geometry/logical_size.h"

namespace mitto {

MinMaxSizesCache::MinMaxSizesCache() = default;

MinMaxSizesCache::~MinMaxSizesCache() = default;

std::optional<MinMaxSizesResult> MinMaxSizesCache::Find(
    LayoutUnit initial_block_size) {
  DCHECK_NE(initial_block_size, kIndefiniteSize);
  const auto it =
      std::ranges::find(cache_, initial_block_size, &Entry::initial_block_size);
  if (it == cache_.end()) {
    return std::nullopt;
  }
  // Shift this result to the back of the cache.
  std::rotate(it, it + 1, cache_.end());
  return MinMaxSizesResult(cache_.back().sizes,
                           cache_.back().depends_on_block_constraints);
}

void MinMaxSizesCache::Add(const MinMaxSizes& sizes,
                           LayoutUnit initial_block_size,
                           bool depends_on_block_constraints) {
  // We shouldn't be adding a duplicate key - we should've had a hit instead.
  DCHECK(!std::ranges::contains(cache_, initial_block_size,
                                &Entry::initial_block_size));

  // Trim the cache if its going to exceed its max entries.
  if (cache_.size() == kMaxCacheEntries) {
    cache_.erase(cache_.begin());
  }
  cache_.push_back({sizes, initial_block_size, depends_on_block_constraints});
}

}  // namespace mitto
