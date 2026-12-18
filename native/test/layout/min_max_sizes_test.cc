// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the min-content and max-content sizes, which are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/min_max_size_test.cc
// Upstream: third_party/blink/renderer/core/layout/min_max_sizes_cache_test.cc

#include "mitto/layout/min_max_sizes.h"

#include "mitto/layout/min_max_sizes_cache.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(MinMaxSizesTest, ShrinkToFit) {
  MinMaxSizes sizes;

  sizes.min_size = LayoutUnit(100);
  sizes.max_size = LayoutUnit(200);
  EXPECT_EQ(LayoutUnit(200), sizes.ShrinkToFit(LayoutUnit(300)));

  sizes.min_size = LayoutUnit(100);
  sizes.max_size = LayoutUnit(300);
  EXPECT_EQ(LayoutUnit(200), sizes.ShrinkToFit(LayoutUnit(200)));

  sizes.min_size = LayoutUnit(200);
  sizes.max_size = LayoutUnit(300);
  EXPECT_EQ(LayoutUnit(200), sizes.ShrinkToFit(LayoutUnit(100)));
}

TEST(MinMaxSizesCacheTest, Eviction) {
  MinMaxSizesCache cache;

  // Populate the cache with the max number of entries.
  for (size_t i = 0; i < MinMaxSizesCache::kMaxCacheEntries; ++i) {
    cache.Add({LayoutUnit(), LayoutUnit()}, LayoutUnit(i), true);
  }

  // "find" the "0th" entry.
  cache.Find(LayoutUnit(0u));

  // Add a new entry to kick out the "1st" entry.
  cache.Add({LayoutUnit(), LayoutUnit()},
            LayoutUnit(MinMaxSizesCache::kMaxCacheEntries), true);

  EXPECT_TRUE(cache.Find(LayoutUnit(0u)).has_value());
  EXPECT_FALSE(cache.Find(LayoutUnit(1u)).has_value());
}

}  // namespace

}  // namespace mitto
