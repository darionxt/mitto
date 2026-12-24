// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Places the items of a grid: those with definite lines first, then the rest
// by the auto-placement algorithm, sparse or dense.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_placement.h
// Upstream: third_party/blink/renderer/core/layout/grid/grid_placement.cc

#ifndef MITTO_LAYOUT_GRID_GRID_PLACEMENT_H_
#define MITTO_LAYOUT_GRID_GRID_PLACEMENT_H_

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/check.h"
#include "base/dcheck_is_on.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_line_resolver.h"
#include "mitto/layout/grid/grid_track_collection.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_grid_types.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class GridItems;

// This class encapsulates the Grid Item Placement Algorithm described by
// https://drafts.csswg.org/css-grid/#auto-placement-algo
class GridPlacement {
  CPPGC_STACK_ALLOCATED();

 public:
  enum class PackingBehavior { kSparse, kDense };

  GridPlacement(const ComputedStyle& grid_style,
                const GridLineResolver& line_resolver);

  GridPlacementData RunAutoPlacementAlgorithm(const GridItems& grid_items);

  // Helper function to resolve start and end lines of out of flow items.
  static void ResolveOutOfFlowItemGridLines(
      const GridLayoutTrackCollection& track_collection,
      const GridLineResolver& line_resolver,
      const ComputedStyle& grid_style,
      const ComputedStyle& item_style,
      uint32_t start_offset,
      uint32_t* start_line,
      uint32_t* end_line);

 private:
  enum class CursorMovementBehavior { kAuto, kForceMajorLine, kForceMinorLine };

  struct GridPosition {
    bool operator<=(const GridPosition& other) const;
    bool operator<(const GridPosition& other) const;

    uint32_t major_line{0};
    uint32_t minor_line{0};
  };

  // An item in the list of those placed, ordered by where they start, which
  // Blink keeps as a WTF::DoublyLinkedList.
  class PlacedGridItem final {
   public:
    PlacedGridItem(const GridArea& position,
                   GridTrackSizingDirection major_direction,
                   GridTrackSizingDirection minor_direction);

    bool operator<(const PlacedGridItem& rhs) const {
      return start_ < rhs.start_;
    }

    GridPosition Start() const { return start_; }
    GridPosition End() const { return end_; }
    GridPosition EndOnPreviousMajorLine() const;

    uint32_t MajorStartLine() const { return start_.major_line; }
    uint32_t MinorStartLine() const { return start_.minor_line; }
    uint32_t MajorEndLine() const { return end_.major_line; }
    uint32_t MinorEndLine() const { return end_.minor_line; }

    PlacedGridItem* Next() const { return next_; }
    PlacedGridItem* Prev() const { return prev_; }
    void SetNext(PlacedGridItem* next) { next_ = next; }
    void SetPrev(PlacedGridItem* prev) { prev_ = prev; }

   private:
    GridPosition start_, end_;
    // The list's owner has its items too, so both are gone together.
    RAW_PTR_EXCLUSION PlacedGridItem* next_{nullptr};
    RAW_PTR_EXCLUSION PlacedGridItem* prev_{nullptr};
  };

  class AutoPlacementCursor {
   public:
    explicit AutoPlacementCursor(const PlacedGridItem* first_placed_item);
    // Out of line, as Chromium's style wants of a class that holds a vector.
    AutoPlacementCursor& operator=(AutoPlacementCursor&&);
    ~AutoPlacementCursor();

    void MoveCursorToFitGridSpan(
        const uint32_t major_span_size,
        const uint32_t minor_span_size,
        const uint32_t minor_max_end_line,
        const CursorMovementBehavior movement_behavior);
    void MoveToMajorLine(const uint32_t major_line);
    void MoveToMinorLine(const uint32_t minor_line);

    void InsertPlacedItemAtCurrentPosition(
        const PlacedGridItem* new_placed_item);

    uint32_t MajorLine() const { return current_position_.major_line; }
    uint32_t MinorLine() const { return current_position_.minor_line; }

    const PlacedGridItem* NextPlacedItem() const { return next_placed_item_; }

   private:
    // Comparer needed to use |items_overlapping_major_line_| as a heap.
    struct {
      bool operator()(const PlacedGridItem* lhs,
                      const PlacedGridItem* rhs) const {
        return rhs->End() < lhs->End();
      }
    } ComparePlacedGridItemsByEnd;

    void MoveToNextMajorLine(bool allow_minor_line_movement);
    void UpdateItemsOverlappingMajorLine();

    std::vector<const PlacedGridItem*> items_overlapping_major_line_;
    bool should_move_to_next_item_major_end_line_ : 1;
    // Excluded for performance reasons: this cursor is short-lived, so BRP
    // ref-count churn would cost more than the protection is worth.
    RAW_PTR_EXCLUSION const PlacedGridItem* next_placed_item_;
    GridPosition current_position_;
  };

  struct PlacedGridItemsList {
    void AppendCurrentItemsToOrderedList();
    PlacedGridItem* FirstPlacedItem() { return ordered_list.Head(); }

    std::vector<std::unique_ptr<PlacedGridItem>> item_vector;
    // The list of `item_vector`'s items in order, which they own.
    struct OrderedList {
      bool empty() const { return !head; }
      PlacedGridItem* Head() const { return head; }
      PlacedGridItem* Tail() const { return tail; }
      void Append(PlacedGridItem* item);
      // After `insertion_point`, or first where it is null.
      void InsertAfter(PlacedGridItem* item, PlacedGridItem* insertion_point);

      raw_ptr<PlacedGridItem> head = nullptr;
      raw_ptr<PlacedGridItem> tail = nullptr;
    };

    OrderedList ordered_list;
    bool needs_to_sort_item_vector : 1;
  };

  using PositionVector = std::vector<GridArea*>;

  // Place non auto-positioned elements from |grid_items|; returns true if any
  // item needs to resolve an automatic position. Otherwise, false.
  bool PlaceNonAutoGridItems(
      const GridItems& grid_items,
      PlacedGridItemsList* placed_items,
      PositionVector* positions_locked_to_major_axis,
      PositionVector* positions_not_locked_to_major_axis);
  // Place elements from |grid_items| that have a definite position on the major
  // axis but need auto-placement on the minor axis.
  void PlaceGridItemsLockedToMajorAxis(
      const PositionVector& positions_locked_to_major_axis,
      PlacedGridItemsList* placed_items);
  // Place an item that has a definite position on the minor axis but need
  // auto-placement on the major axis.
  void PlaceAutoMajorAxisGridItem(GridArea* position,
                                  PlacedGridItemsList* placed_items,
                                  AutoPlacementCursor* placement_cursor) const;
  // Place an item that needs auto-placement on both the major and minor axis.
  void PlaceAutoBothAxisGridItem(GridArea* position,
                                 PlacedGridItemsList* placed_items,
                                 AutoPlacementCursor* placement_cursor) const;
  // Update the list of placed grid items and auto-placement cursor using the
  // resolved position of the specified grid item.
  void PlaceGridItemAtCursor(const GridArea& position,
                             PlacedGridItemsList* placed_items,
                             AutoPlacementCursor* placement_cursor) const;
  // After the auto-placement algorithm is done, if we're placing items within a
  // subgrid, clamp their resolved positions to the subgrid's explicit grid.
  void ClampGridItemsToFitSubgridArea(GridTrackSizingDirection track_direction);

  void ClampMinorMaxToSubgridArea();

  bool HasSparsePacking() const;

  // The maximum end line for a given direction, not counting implicit tracks.
  // For subgrids, this gets clamped by the subgrid span size.
  uint32_t IntrinsicEndLine(GridTrackSizingDirection track_direction) const;

#if DCHECK_IS_ON()
  bool auto_placement_algorithm_called_{false};
#endif

  GridPlacementData placement_data_;
  PackingBehavior packing_behavior_;
  GridTrackSizingDirection major_direction_;
  GridTrackSizingDirection minor_direction_;
  uint32_t minor_max_end_line_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_PLACEMENT_H_
