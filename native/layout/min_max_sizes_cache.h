// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The min-content and max-content sizes of a box for the block-sizes that it
// was last asked for.
//
// Upstream: third_party/blink/renderer/core/layout/min_max_sizes_cache.h

#ifndef MITTO_LAYOUT_MIN_MAX_SIZES_CACHE_H_
#define MITTO_LAYOUT_MIN_MAX_SIZES_CACHE_H_

#include <cstddef>
#include <optional>
#include <vector>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

// Implements an N-way LRU cache for min/max sizes.
//
// Some layout algorithms (grid in particular) query the min/max sizes of an
// element multiple times with different initial block-size each time.
//
// These sizes can differ when there is something dependent on that size -
// an element with an aspect-ratio with "height:100%" for example.
//
// This cache is designed to handle these cases.
class MinMaxSizesCache final {
 public:
  // A single layout pass can add up to 10 entries into this cache due to
  // grid's multi-pass algorithm.
  static constexpr size_t kMaxCacheEntries = 8;

  MinMaxSizesCache();
  MinMaxSizesCache(const MinMaxSizesCache&) = delete;
  MinMaxSizesCache& operator=(const MinMaxSizesCache&) = delete;
  ~MinMaxSizesCache();

  // Given an initial block-size returns a min/max sizes result if one matches.
  std::optional<MinMaxSizesResult> Find(LayoutUnit initial_block_size);

  // Adds a result to the cache. NOTE: the entry shouldn't already exist.
  void Add(const MinMaxSizes& sizes,
           LayoutUnit initial_block_size,
           bool depends_on_block_constraints);

  void Clear() { cache_.clear(); }

 private:
  // NOTE: To keep this struct small we unpack the `MinMaxSizesResult`.
  struct Entry {
    MinMaxSizes sizes;
    LayoutUnit initial_block_size;
    bool depends_on_block_constraints;
  };

  // The last used one is the last.
  std::vector<Entry> cache_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_MIN_MAX_SIZES_CACHE_H_
