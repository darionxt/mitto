// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tracks of a grid in one direction: the ranges of lines that its items
// and repeaters start and end at, the sets of tracks in each, and their sizes
// and offsets.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_track_collection.h
// Upstream: third_party/blink/renderer/core/layout/grid/grid_track_collection.cc

#ifndef MITTO_LAYOUT_GRID_GRID_TRACK_COLLECTION_H_
#define MITTO_LAYOUT_GRID_GRID_TRACK_COLLECTION_H_

#include <stdint.h>

#include <algorithm>
#include <type_traits>
#include <vector>

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_grid_types.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// |GridTrackCollectionBase| provides an implementation for some shared
// functionality on grid collections, specifically binary search on the
// collection to get the range that contains a specific grid line.
class GridTrackCollectionBase {
 public:
  virtual ~GridTrackCollectionBase() = default;

  // Returns the number of track ranges in the collection.
  virtual uint32_t RangeCount() const = 0;
  // Returns the start line of a given track range.
  virtual uint32_t RangeStartLine(uint32_t range_index) const = 0;
  // Returns the number of tracks in a given track range.
  virtual uint32_t RangeTrackCount(uint32_t range_index) const = 0;

  // Returns the end line of a given track range.
  uint32_t RangeEndLine(uint32_t range_index) const;
  // Gets the index of the range that contains the given grid line.
  uint32_t RangeIndexFromGridLine(uint32_t grid_line) const;
};

class TrackSpanProperties {
 public:
  enum PropertyId : unsigned {
    kNoPropertyId = 0,
    kHasAutoMinimumTrack = 1 << 0,
    kHasFixedMaximumTrack = 1 << 1,
    kHasFixedMinimumTrack = 1 << 2,
    kHasFlexibleTrack = 1 << 3,
    kHasIntrinsicTrack = 1 << 4,
    kHasNonDefiniteTrack = 1 << 5,
    kIsCollapsed = 1 << 6,
    kIsDependentOnAvailableSize = 1 << 7,
    kIsImplicit = 1 << 8,
    kIsAutoRepeat = 1 << 9,
  };

  inline bool HasProperty(PropertyId id) const { return bitmask_ & id; }
  inline void ResetType() {
    bitmask_ &= kIsCollapsed | kIsImplicit | kIsAutoRepeat;
  }
  inline void SetProperty(PropertyId id) { bitmask_ |= id; }

  bool operator==(const TrackSpanProperties&) const = default;

  inline TrackSpanProperties& operator|=(const TrackSpanProperties& other) {
    bitmask_ |= other.bitmask_;
    return *this;
  }

 private:
  uint32_t bitmask_{kNoPropertyId};
};

struct GridRange {
  bool IsCollapsed() const;
  bool IsImplicit() const;
  bool IsAutoRepeat() const;

  void SetIsCollapsed();
  void SetIsImplicit();
  void SetIsAutoRepeat();

  bool operator==(const GridRange&) const = default;

  uint32_t begin_set_index;
  uint32_t repeater_index;
  uint32_t repeater_offset;
  uint32_t set_count;
  uint32_t start_line;
  uint32_t track_count;

  TrackSpanProperties properties;
};

using GridRangeVector = std::vector<GridRange>;

struct GridTrackBaselines : public cppgc::GarbageCollected<GridTrackBaselines> {
  // Out of line, as Chromium's style wants of a struct that holds vectors.
  GridTrackBaselines();
  GridTrackBaselines(const GridTrackBaselines&);
  GridTrackBaselines& operator=(const GridTrackBaselines&);
  ~GridTrackBaselines();

  void Reset(uint32_t set_count) {
    major.resize(set_count);
    minor.resize(set_count);
    std::fill(major.begin(), major.end(), LayoutUnit::Min());
    std::fill(minor.begin(), minor.end(), LayoutUnit::Min());
  }

  bool operator==(const GridTrackBaselines& other) const {
    return major == other.major && minor == other.minor;
  }

  void Trace(cppgc::Visitor*) const {}

  std::vector<LayoutUnit> major;
  std::vector<LayoutUnit> minor;
};

class GridRangeBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  GridRangeBuilder() = delete;

  GridRangeBuilder(const ComputedStyle& grid_style,
                   GridTrackSizingDirection track_direction,
                   uint32_t auto_repetitions,
                   uint32_t start_offset);
  ~GridRangeBuilder();

  // Ensures that after FinalizeRanges is called, a range will start at the
  // |start_line|, a range will end at |start_line| + |span_length|.
  // |grid_item_start_range_index| and |grid_item_end_range_index| will be
  // written to during |FinalizeRanges|.
  void EnsureTrackCoverage(uint32_t start_line,
                           uint32_t span_length,
                           uint32_t* grid_item_start_range_index,
                           uint32_t* grid_item_end_range_index);

  // Build the collection of ranges based on information provided through the
  // specified tracks and `EnsureTrackCoverage`. If `needs_intrinsic_track_size`
  // is true, that means we are in a track sizing pass to computed a repeat tack
  // definition of intrinsic sized tracks.
  GridRangeVector FinalizeRanges(bool needs_intrinsic_track_size = false);

 private:
  friend class GridTrackCollectionTest;

  // This structure represents the grid line boundaries of a repeater or item
  // placed on the implicit grid. For the latter, a pointer to its respective
  // range start/end index is provided to cache its value during
  // |FinalizeRanges|.
  struct TrackBoundaryToRangePair {
    explicit TrackBoundaryToRangePair(
        uint32_t grid_line,
        uint32_t* grid_item_range_index_to_cache = nullptr)
        : grid_line(grid_line),
          grid_item_range_index_to_cache(grid_item_range_index_to_cache) {}
    uint32_t grid_line;
    raw_ptr<uint32_t, DanglingUntriaged> grid_item_range_index_to_cache;
  };

  // `is_subgridded_axis` stands for Blink's GridTrackList::IsSubgriddedAxis(),
  // which mitto's style has on the computed list.
  GridRangeBuilder(const GridTrackList& explicit_tracks,
                   const GridTrackList& implicit_tracks,
                   uint32_t auto_repetitions,
                   uint32_t start_offset = 0,
                   bool is_subgridded_axis = false);

  uint32_t auto_repetitions_;
  uint32_t start_offset_;

  bool must_sort_grid_lines_{false};
  bool is_subgridded_axis_;

  // Stores the grid's explicit and implicit tracks.
  const GridTrackList& explicit_tracks_;
  const GridTrackList& implicit_tracks_;

  // Starting and ending tracks mark where ranges will start and end.
  // The corresponding range_index will be written to during |FinalizeRanges|.
  // Once the ranges have been built in FinalizeRanges, these are cleared.
  std::vector<TrackBoundaryToRangePair> start_lines_;
  std::vector<TrackBoundaryToRangePair> end_lines_;
};

class GridLayoutTrackCollection
    : public cppgc::GarbageCollected<GridLayoutTrackCollection>,
      public GridTrackCollectionBase {
 public:
  struct SetGeometry {
    explicit SetGeometry(LayoutUnit offset, uint32_t track_count = 0)
        : offset(offset), track_count(track_count) {}

    bool operator==(const SetGeometry&) const = default;

    LayoutUnit offset;
    uint32_t track_count;
  };

  explicit GridLayoutTrackCollection(GridTrackSizingDirection track_direction);
  ~GridLayoutTrackCollection() override;

  GridLayoutTrackCollection() = delete;

  // Don't allow this class to be used for grid sizing.
  virtual bool IsForSizing() const;

  bool operator==(const GridLayoutTrackCollection& other) const;

  // GridTrackCollectionBase overrides.
  uint32_t RangeCount() const override;
  uint32_t RangeStartLine(uint32_t range_index) const override;
  uint32_t RangeTrackCount(uint32_t range_index) const override;

  // Returns the number of sets spanned by a given track range.
  uint32_t RangeSetCount(uint32_t range_index) const;
  // Return the index of the first set spanned by a given track range.
  uint32_t RangeBeginSetIndex(uint32_t range_index) const;
  // Returns the track span properties of the range at position |range_index|.
  TrackSpanProperties RangeProperties(uint32_t range_index) const;

  uint32_t EndLineOfImplicitGrid() const;
  // Returns true if |grid_line| is contained within the implicit grid.
  bool IsGridLineWithinImplicitGrid(uint32_t grid_line) const;

  uint32_t GetSetCount() const;
  LayoutUnit GetSetOffset(uint32_t set_index) const;
  uint32_t GetSetTrackCount(uint32_t set_index) const;

  // Returns the accumulated extra margin at the start/end of the specified set;
  // if no index is specified, returns the extra margin of the grid container.
  LayoutUnit StartExtraMargin(uint32_t set_index = 0) const;
  LayoutUnit EndExtraMargin(uint32_t set_index = kNotFound) const;

  // The accumulated difference between this subgrid's gutter size and its
  // ancestors' gutter sizes. Positive when the subgrid's gutter is larger than
  // the parent's gutter.
  LayoutUnit AccumulatedGutterSizeDelta() const {
    return accumulated_gutter_size_delta_;
  }

  // Increase by `delta` the offset of the set at `set_index`.
  void AdjustSingleSetOffset(uint32_t set_index, LayoutUnit delta);

  // Increase by `delta` the offset of all sets starting from `set_index`.
  void AdjustSetOffsets(uint32_t set_index, LayoutUnit delta);

  // Returns the total size of all sets in the collection.
  LayoutUnit CalculateSetSpanSize() const;
  // Returns the total size of all sets with index in the range [begin, end).
  LayoutUnit CalculateSetSpanSize(uint32_t begin_set_index,
                                  uint32_t end_set_index) const;

  // Creates a track collection containing every |Range| with index in the range
  // [begin, end], including their respective |SetGeometry|.
  //
  // `is_subgrid_auto_placed` should be true when the subgrid's position in
  // this parent is not yet known (e.g., it is auto-placed inside a grid-lanes
  // ancestor).
  GridLayoutTrackCollection* CreateSubgridTrackCollection(
      uint32_t begin_range_index,
      uint32_t end_range_index,
      LayoutUnit subgrid_gutter_size,
      const BoxStrut& subgrid_margin,
      const BoxStrut& subgrid_border_scrollbar_padding,
      GridTrackSizingDirection subgrid_track_direction,
      bool is_opposite_direction_in_root_grid,
      bool is_subgrid_auto_placed = false) const;

  // Creates adjusted baselines for a subgrid's span within its parent,
  // accounting for margins, padding, and gutter size differences.
  GridTrackBaselines* CreateSubgridBaselines(
      uint32_t begin_range_index,
      uint32_t end_range_index,
      LayoutUnit subgrid_gutter_size,
      const BoxStrut& subgrid_margin,
      const BoxStrut& subgrid_border_scrollbar_padding,
      GridTrackSizingDirection subgrid_track_direction,
      bool is_opposite_direction_in_root_grid,
      const GridTrackBaselines& parent_baselines) const;

  GridTrackSizingDirection Direction() const { return track_direction_; }
  LayoutUnit GutterSize() const { return gutter_size_; }

  bool HasFlexibleTrack() const;
  bool HasIndefiniteSet() const;
  bool HasIntrinsicTrack() const;
  bool HasNonDefiniteTrack() const;
  bool IsDependentOnAvailableSize() const;

  uint32_t FirstNonCollapsedLineIndex() const;
  bool HasNonCollapsedLine() const {
    return FirstNonCollapsedLineIndex() != kNotFound;
  }

  const std::vector<uint32_t>& CollapsedTrackIndexes() const {
    return collapsed_track_indexes_;
  }

  virtual void ReleaseTrackSizingData();

  void ValidateSizingData() const {
#if DCHECK_IS_ON()
    DCHECK(!sizing_data_released_);
#endif
  }

  void RestoreSizingData() {
#if DCHECK_IS_ON()
    sizing_data_released_ = false;
#endif
  }

  virtual void Trace(cppgc::Visitor* visitor) const {}

 protected:
  // Checks whether any set in the range [begin, end) is indefinite.
  bool IsSpanningIndefiniteSet(uint32_t begin_set_index,
                               uint32_t end_set_index) const;

  LayoutUnit gutter_size_;
  GridRangeVector ranges_;
  TrackSpanProperties properties_;
  std::vector<SetGeometry> sets_geometry_;
  GridTrackSizingDirection track_direction_;

  // Initially we only know some of the set sizes - others will be indefinite.
  // To represent this we store a vector of the last indefinite indices for each
  // set (or `kNotFound` if every set has been definite so far). This allow us
  // to get the appropriate size if a grid item spans only fixed tracks or
  // `kIndefiniteSize` if it spans an indefinite set. E.g.:
  //
  //   grid-template-rows: auto auto 100px 100px auto 100px;
  //
  // Results in the `last_indefinite_index` vector being:
  //
  //                  | auto | auto | 100px | 100px | auto | 100px |
  //      [ kNotFound ,    0 ,    1 ,     1 ,     1 ,    4 ,     4 ]
  //
  // Various queries (start/end refer to the grid lines):
  //  (start: 0, end: 1) -> indefinite as:
  //      start <= last_indefinite_index[end]
  //  (start: 1, end: 3) -> indefinite as:
  //      start <= last_indefinite_index[end]
  //  (start: 2, end: 4) -> 200px
  //  (start: 5, end: 6) -> 100px
  //  (start: 3, end: 5) -> indefinite as:
  //      start <= last_indefinite_index[end]
  std::vector<uint32_t> last_indefinite_index_;

  LayoutUnit accumulated_gutter_size_delta_;
  LayoutUnit accumulated_start_extra_margin_;
  LayoutUnit accumulated_end_extra_margin_;

  // Collapsed track indexes from auto-fit ranges, populated when
  // `should_store_collapsed_track_indexes` is true at construction.
  std::vector<uint32_t> collapsed_track_indexes_;

#if DCHECK_IS_ON()
  bool sizing_data_released_ = false;
#endif
};

// |GridRangeBuilder::EnsureTrackCoverage| may introduce a range start and/or
// end at the middle of any repeater from the block collection. This will affect
// how some repeated tracks within the same repeater group resolve their track
// sizes; e.g. consider the track list 'repeat(10, auto)' with a grid item
// spanning from the 3rd to the 7th track in the repeater, every track within
// the item's range will grow to fit the content of that item first.
//
// For the track sizing algorithm we want to have separate data (e.g. base size,
// growth limit, etc.) between tracks in different ranges; instead of trivially
// expanding the repeaters, which will limit our implementation to support
// relatively small track counts, we introduce the concept of a "set".
//
// A "set" is a collection of distinct track definitions that compose a range in
// |GridSizingTrackCollection|; each set element stores the number of tracks
// within the range that share its definition. The |GridSet| class represents
// a single element from a set.
//
// As an example, consider the following grid definition:
//   - 'grid-template-columns: repeat(4, 5px 1fr)'
//   - Grid item 1 with 'grid-column: 1 / span 5'
//   - Grid item 2 with 'grid-column: 2 / span 1'
//   - Grid item 3 with 'grid-column: 6 / span 8'
//
// Expanding the track definitions above we would look at the explicit grid:
//   | 5px | 1fr | 5px | 1fr | 5px | 1fr | 5px | 1fr |
//
// This example would produce the following ranges and their respective sets:
//   Range 1:  [1-1], Set 1: {  5px (1) }
//   Range 2:  [2-2], Set 2: {  1fr (1) }
//   Range 3:  [3-5], Set 3: {  5px (2) , 1fr (1) }
//   Range 4:  [6-8], Set 4: {  1fr (2) , 5px (1) }
//   Range 5: [9-13], Set 5: { auto (5) }
//
// Note that, since |GridRangeBuilder|'s ranges are assured to span a single
// repeater and to not cross any grid item's boundary in the respective
// dimension, tracks within a set are "commutative" and can be sized evenly.
struct GridSet {
  explicit GridSet(uint32_t track_count);

  // |is_available_size_indefinite| is used to normalize percentage track
  // sizing functions; from https://drafts.csswg.org/css-grid-2/#track-sizes:
  //   "If the size of the grid container depends on the size of its tracks,
  //   then the <percentage> must be treated as 'auto'".
  GridSet(uint32_t track_count,
          const GridTrackSize& track_definition,
          bool is_available_size_indefinite);

  // Out of line, as Chromium's style wants of a struct with this many
  // fields.
  GridSet(const GridSet&);
  GridSet& operator=(const GridSet&);
  GridSet(GridSet&&);
  GridSet& operator=(GridSet&&);

  float FlexFactor() const;
  LayoutUnit BaseSize() const;
  LayoutUnit GrowthLimit() const;

  void InitBaseSize(LayoutUnit new_base_size);
  void IncreaseBaseSize(LayoutUnit new_base_size);
  void IncreaseGrowthLimit(LayoutUnit new_growth_limit);

  void EnsureGrowthLimitIsNotLessThanBaseSize();
  bool IsGrowthLimitLessThanBaseSize() const;

  uint32_t track_count;
  GridTrackSize track_size;

  // Fields used by the track sizing algorithm.
  LayoutUnit base_size;
  LayoutUnit growth_limit;
  LayoutUnit planned_increase;
  LayoutUnit fit_content_limit;
  LayoutUnit item_incurred_increase;

  bool is_infinitely_growable : 1;
};

class GridSizingTrackCollection final : public GridLayoutTrackCollection {
 public:
  template <bool is_const>
  class SetIteratorBase {
    CPPGC_STACK_ALLOCATED();

   public:
    using TrackCollectionPtr =
        typename std::conditional<is_const,
                                  const GridSizingTrackCollection*,
                                  GridSizingTrackCollection*>::type;
    using GridSetRef =
        typename std::conditional<is_const, const GridSet&, GridSet&>::type;

    SetIteratorBase(TrackCollectionPtr track_collection,
                    uint32_t begin_set_index,
                    uint32_t end_set_index)
        : track_collection_(track_collection),
          current_set_index_(begin_set_index),
          end_set_index_(end_set_index) {
      DCHECK(track_collection_);
      DCHECK_LE(current_set_index_, end_set_index_);
      DCHECK_LE(end_set_index_, track_collection_->GetSetCount());
    }

    bool IsAtEnd() const {
      DCHECK_LE(current_set_index_, end_set_index_);
      return current_set_index_ == end_set_index_;
    }

    bool MoveToNextSet() {
      current_set_index_ = std::min(current_set_index_ + 1, end_set_index_);
      return current_set_index_ < end_set_index_;
    }

    GridSetRef CurrentSet() const {
      DCHECK_LT(current_set_index_, end_set_index_);
      return track_collection_->GetSetAt(current_set_index_);
    }

   private:
    TrackCollectionPtr track_collection_;
    uint32_t current_set_index_;
    uint32_t end_set_index_;
  };

  typedef SetIteratorBase<false> SetIterator;
  typedef SetIteratorBase<true> ConstSetIterator;

  GridSizingTrackCollection() = delete;
  GridSizingTrackCollection(GridSizingTrackCollection&&) = delete;
  GridSizingTrackCollection(const GridSizingTrackCollection&) = delete;
  GridSizingTrackCollection& operator=(GridSizingTrackCollection&&) = delete;
  GridSizingTrackCollection& operator=(const GridSizingTrackCollection&) =
      delete;

  explicit GridSizingTrackCollection(
      GridRangeVector&& ranges,
      GridTrackSizingDirection track_direction = kForColumns,
      bool should_store_collapsed_track_indexes = false);
  ~GridSizingTrackCollection() override;

  // This class should be specifically used for grid sizing.
  bool IsForSizing() const override;

  // Returns a reference to the set located at position |set_index|.
  GridSet& GetSetAt(uint32_t set_index);
  const GridSet& GetSetAt(uint32_t set_index) const;
  // Returns an iterator for all the sets contained in this collection.
  SetIterator GetSetIterator();
  ConstSetIterator GetConstSetIterator() const;
  // Returns an iterator for every set in this collection's |sets_| located at
  // an index in the interval [begin_set_index, end_set_index).
  SetIterator GetSetIterator(uint32_t begin_set_index, uint32_t end_set_index);

  uint32_t NonCollapsedTrackCount() const { return non_collapsed_track_count_; }
  LayoutUnit TotalTrackSize() const;

  void BuildSets(const ComputedStyle& container_style,
                 const LogicalSize& container_available_size);
  void SetIndefiniteGrowthLimitsToBaseSize();

  void ReleaseTrackSizingData() override;

  // Caches the geometry of definite sets; this is useful when building the sets
  // of a subgrid since we need to determine whether its available size (i.e.,
  // the grid area it spans on its parent grid) is definite or not.
  void CacheDefiniteSetsGeometry();
  // Caches the geometry of the initialized sets' growth limit if they're
  // definite; this will be used to measure grid item contributions.
  void CacheInitializedSetsGeometry(LayoutUnit first_set_offset);
  // Caches the final geometry used to layout grid items.
  void FinalizeSetsGeometry(LayoutUnit first_set_offset,
                            LayoutUnit override_gutter_size);

 private:
  friend class GridLayoutAlgorithmTest;
  friend class GridTrackCollectionTest;

  // These methods are internal implementations also used in testing.
  void BuildSets(const GridTrackList& explicit_track_list,
                 const GridTrackList& implicit_track_list,
                 bool is_subgridded_axis,
                 bool is_available_size_indefinite = true);
  void InitializeSets(LayoutUnit grid_available_size = kIndefiniteSize);

  uint32_t non_collapsed_track_count_{0};

  // A vector of every set element that compose the entire collection's ranges;
  // track definitions from the same set are stored in consecutive positions,
  // preserving the order in which the definitions appear in their range.
  std::vector<GridSet> sets_;
};

template <>
struct DowncastTraits<GridSizingTrackCollection> {
  static bool AllowFrom(const GridLayoutTrackCollection& layout_collection) {
    return layout_collection.IsForSizing();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_TRACK_COLLECTION_H_
