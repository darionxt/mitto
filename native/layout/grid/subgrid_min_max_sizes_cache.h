// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The minimum and maximum sizes of a subgrid, kept with the layout data that
// they were worked out from.
//
// Upstream: third_party/blink/renderer/core/layout/grid/subgrid_min_max_sizes_cache.h

#ifndef MITTO_LAYOUT_GRID_SUBGRID_MIN_MAX_SIZES_CACHE_H_
#define MITTO_LAYOUT_GRID_SUBGRID_MIN_MAX_SIZES_CACHE_H_

#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_track_collection.h"
#include "mitto/layout/min_max_sizes.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class SubgridMinMaxSizesCache
    : public cppgc::GarbageCollected<SubgridMinMaxSizesCache> {
 public:
  SubgridMinMaxSizesCache() = delete;
  SubgridMinMaxSizesCache(const SubgridMinMaxSizesCache&) = delete;
  SubgridMinMaxSizesCache& operator=(const SubgridMinMaxSizesCache&) = delete;

  SubgridMinMaxSizesCache(MinMaxSizes&& min_max_sizes,
                          const GridLayoutData& layout_data);

  bool IsValidFor(const GridLayoutData& layout_data) const {
    return *layout_data.OnlySubgriddedCollection() ==
           *opposite_axis_subgridded_tracks_;
  }

  const MinMaxSizes& CachedMinMaxSizes() const { return cached_min_max_sizes_; }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(opposite_axis_subgridded_tracks_);
  }

 private:
  // The intrinsic sizes of a subgrid's standalone axis might change when the
  // subgridded tracks in the opposite axis change. We keep a copy of these
  // tracks to check if the cache is reusable with the new layout data.
  cppgc::Member<const GridLayoutTrackCollection>
      opposite_axis_subgridded_tracks_;

  MinMaxSizes cached_min_max_sizes_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_SUBGRID_MIN_MAX_SIZES_CACHE_H_
