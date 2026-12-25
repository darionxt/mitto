// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The lines of a grid that have one name, from the track list and from the
// areas.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_named_line_collection.h
// Upstream: third_party/blink/renderer/core/layout/grid/grid_named_line_collection.cc

#ifndef MITTO_LAYOUT_GRID_GRID_NAMED_LINE_COLLECTION_H_
#define MITTO_LAYOUT_GRID_GRID_NAMED_LINE_COLLECTION_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "mitto/style/style_grid_types.h"

namespace mitto {

class GridNamedLineCollection {
  STACK_ALLOCATED();

 public:
  GridNamedLineCollection(std::u16string_view named_line,
                          GridTrackSizingDirection track_direction,
                          const NamedGridLinesMap& implicit_grid_line_names,
                          const NamedGridLinesMap& explicit_grid_line_names,
                          const ComputedGridTrackList& computed_grid_track_list,
                          uint32_t last_line,
                          uint32_t auto_repeat_tracks_count,
                          bool is_subgridded_to_parent);

  GridNamedLineCollection(const GridNamedLineCollection&) = delete;
  GridNamedLineCollection& operator=(const GridNamedLineCollection&) = delete;

  bool HasNamedLines() const;
  uint32_t FirstPosition() const;

  bool Contains(uint32_t line) const;

 private:
  bool HasExplicitNamedLines() const;
  // Returns true if the author specified auto repeat tracks, but they were
  // collapsed to zero repeats. Only possible for subgrids.
  bool HasCollapsedAutoRepeat() const;
  uint32_t FirstExplicitPosition() const;
  const std::vector<size_t>* named_lines_indexes_ = nullptr;
  const std::vector<size_t>* auto_repeat_named_lines_indexes_ = nullptr;
  const std::vector<size_t>* implicit_named_lines_indexes_ = nullptr;

  bool is_standalone_grid_;
  uint32_t insertion_point_;
  uint32_t last_line_;
  uint32_t auto_repeat_total_tracks_;
  uint32_t auto_repeat_track_list_length_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_NAMED_LINE_COLLECTION_H_
