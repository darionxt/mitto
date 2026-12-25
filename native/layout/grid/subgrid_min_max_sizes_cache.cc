// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/grid/subgrid_min_max_sizes_cache.h"

#include <utility>

#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

SubgridMinMaxSizesCache::SubgridMinMaxSizesCache(
    MinMaxSizes&& min_max_sizes,
    const GridLayoutData& layout_data)
    : opposite_axis_subgridded_tracks_(layout_data.OnlySubgriddedCollection()),
      cached_min_max_sizes_(std::move(min_max_sizes)) {}

}  // namespace mitto
