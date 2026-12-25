// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which baselines a grid takes from its items: those of its first and last
// rows, in grid order.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_baseline_accumulator.h

#ifndef MITTO_LAYOUT_GRID_GRID_BASELINE_ACCUMULATOR_H_
#define MITTO_LAYOUT_GRID_GRID_BASELINE_ACCUMULATOR_H_

#include <stdint.h>

#include <optional>

#include "mitto/fonts/font_baseline.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/grid/grid_layout_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

// Determining the grid's baseline is prioritized based on grid order (as
// opposed to DOM order). The baseline of the grid is determined by the first
// grid item with baseline alignment in the first row. If no items have
// baseline alignment, fall back to the first item in row-major order.
class GridBaselineAccumulator : public BaselineAccumulator {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit GridBaselineAccumulator(FontBaseline font_baseline)
      : font_baseline_(font_baseline) {}

  void Accumulate(const GridItemData& grid_item,
                  const LogicalBoxFragment& fragment,
                  const LayoutUnit block_offset,
                  LayoutUnit item_stacking_position,
                  bool item_moved_to_earlier_opening) override;

  void Accumulate(const GridItemData& grid_item,
                  const LogicalBoxFragment& fragment,
                  const LayoutUnit block_offset) {
    auto StartsBefore = [](const GridArea& a, const GridArea& b) -> bool {
      // Me need to check for `IsTranslatedDefinite` everywhere because this is
      // also used with grid-lanes which only has one grid axis.
      if (a.rows.IsTranslatedDefinite() && b.rows.IsTranslatedDefinite()) {
        if (a.rows.StartLine() < b.rows.StartLine()) {
          return true;
        }
        if (a.rows.StartLine() > b.rows.StartLine()) {
          return false;
        }
      }
      if (a.columns.IsTranslatedDefinite() &&
          b.columns.IsTranslatedDefinite()) {
        return a.columns.StartLine() < b.columns.StartLine();
      }
      return false;
    };
    auto EndsAfter = [](const GridArea& a, const GridArea& b) -> bool {
      if (a.rows.IsTranslatedDefinite() && b.rows.IsTranslatedDefinite()) {
        if (a.rows.EndLine() > b.rows.EndLine()) {
          return true;
        }
        if (a.rows.EndLine() < b.rows.EndLine()) {
          return false;
        }
      }

      if (a.columns.IsTranslatedDefinite() &&
          b.columns.IsTranslatedDefinite()) {
        // Use greater-or-equal to prefer the "last" grid-item.
        return a.columns.EndLine() >= b.columns.EndLine();
      }
      return false;
    };

    if (!first_fallback_baseline_ ||
        StartsBefore(grid_item.resolved_position,
                     first_fallback_baseline_->resolved_position)) {
      first_fallback_baseline_.emplace(
          grid_item.resolved_position,
          block_offset + fragment.FirstBaselineOrSynthesize(font_baseline_));
    }

    if (!last_fallback_baseline_ ||
        EndsAfter(grid_item.resolved_position,
                  last_fallback_baseline_->resolved_position)) {
      last_fallback_baseline_.emplace(
          grid_item.resolved_position,
          block_offset + fragment.LastBaselineOrSynthesize(font_baseline_));
    }

    // Keep track of the first/last set which has content.
    const auto& set_indices = grid_item.SetIndices(kForRows);
    if (first_set_index_ == kNotFound || set_indices.begin < first_set_index_) {
      first_set_index_ = set_indices.begin;
    }
    if (last_set_index_ == kNotFound || set_indices.end - 1 > last_set_index_) {
      last_set_index_ = set_indices.end - 1;
    }
  }

  void AccumulateRows(const GridLayoutTrackCollection& rows,
                      const GridTrackBaselines& baselines) {
    for (uint32_t i = 0; i < rows.GetSetCount(); ++i) {
      LayoutUnit set_offset = rows.GetSetOffset(i);
      LayoutUnit major_baseline = baselines.major[i];
      if (major_baseline != LayoutUnit::Min()) {
        LayoutUnit baseline_offset = set_offset + major_baseline;
        if (!first_major_baseline_) {
          first_major_baseline_.emplace(i, baseline_offset);
        }
        last_major_baseline_.emplace(i, baseline_offset);
      }

      LayoutUnit minor_baseline = baselines.minor[i];
      if (minor_baseline != LayoutUnit::Min()) {
        LayoutUnit baseline_offset =
            set_offset + rows.CalculateSetSpanSize(i, i + 1) - minor_baseline;
        if (!first_minor_baseline_) {
          first_minor_baseline_.emplace(i, baseline_offset);
        }
        last_minor_baseline_.emplace(i, baseline_offset);
      }
    }
  }

  std::optional<LayoutUnit> FirstBaseline() const override;
  std::optional<LayoutUnit> LastBaseline() const override;

 private:
  struct SetIndexAndBaseline {
    SetIndexAndBaseline(uint32_t set_index, LayoutUnit baseline)
        : set_index(set_index), baseline(baseline) {}
    uint32_t set_index;
    LayoutUnit baseline;
  };
  struct PositionAndBaseline {
    PositionAndBaseline(const GridArea& resolved_position, LayoutUnit baseline)
        : resolved_position(resolved_position), baseline(baseline) {}
    GridArea resolved_position;
    LayoutUnit baseline;
  };

  FontBaseline font_baseline_;
  uint32_t first_set_index_ = kNotFound;
  uint32_t last_set_index_ = kNotFound;

  std::optional<SetIndexAndBaseline> first_major_baseline_;
  std::optional<SetIndexAndBaseline> first_minor_baseline_;
  std::optional<PositionAndBaseline> first_fallback_baseline_;

  std::optional<SetIndexAndBaseline> last_major_baseline_;
  std::optional<SetIndexAndBaseline> last_minor_baseline_;
  std::optional<PositionAndBaseline> last_fallback_baseline_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_BASELINE_ACCUMULATOR_H_
