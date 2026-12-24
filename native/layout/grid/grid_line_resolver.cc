// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/grid/grid_line_resolver.h"

#include <stdlib.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/layout/grid/grid_named_line_collection.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

inline GridTrackSizingDirection DirectionFromSide(GridPositionSide side) {
  return side == kColumnStartSide || side == kColumnEndSide ? kForColumns
                                                            : kForRows;
}

inline std::u16string ImplicitNamedGridLineForSide(
    std::u16string_view line_name,
    GridPositionSide side) {
  return std::u16string(line_name) +
         ((side == kColumnStartSide || side == kRowStartSide) ? u"-start"
                                                              : u"-end");
}

// Blink's ComputedGridTemplateAreas::CreateImplicitNamedGridLinesFromGridArea()
// for the areas that a subgrid merges.
NamedGridLinesMap CreateImplicitNamedGridLinesFromGridArea(
    const NamedGridAreaMap& named_areas,
    GridTrackSizingDirection direction) {
  NamedGridLinesMap named_grid_lines;
  for (const auto& [name, area] : named_areas) {
    const GridSpan area_span = direction == kForRows ? area.rows : area.columns;
    std::vector<size_t>& starts = named_grid_lines[name + u"-start"];
    starts.push_back(area_span.StartLine());
    std::ranges::sort(starts);
    std::vector<size_t>& ends = named_grid_lines[name + u"-end"];
    ends.push_back(area_span.EndLine());
    std::ranges::sort(ends);
  }
  return named_grid_lines;
}

}  // namespace

GridLineResolver::GridLineResolver(const ComputedStyle& grid_style,
                                   uint32_t column_auto_repetitions,
                                   uint32_t row_auto_repetitions)
    : style_(&grid_style),
      column_auto_repetitions_(column_auto_repetitions),
      row_auto_repetitions_(row_auto_repetitions) {}

GridLineResolver::GridLineResolver(const GridLineResolver&) = default;

GridLineResolver& GridLineResolver::operator=(const GridLineResolver&) =
    default;

GridLineResolver::GridLineResolver(GridLineResolver&&) = default;

GridLineResolver& GridLineResolver::operator=(GridLineResolver&&) = default;

GridLineResolver::~GridLineResolver() = default;

GridLineResolver::GridLineResolver(const ComputedStyle& grid_style,
                                   const GridLineResolver& parent_line_resolver,
                                   GridArea subgrid_area,
                                   uint32_t column_auto_repetitions,
                                   uint32_t row_auto_repetitions)
    : style_(&grid_style),
      column_auto_repetitions_(column_auto_repetitions),
      row_auto_repetitions_(row_auto_repetitions),
      subgridded_columns_merged_explicit_grid_line_names_(
          grid_style.TemplateTracks(kForColumns).named_lines),
      subgridded_rows_merged_explicit_grid_line_names_(
          grid_style.TemplateTracks(kForRows).named_lines) {
  const bool has_subgridded_columns =
      subgrid_area.columns.IsTranslatedDefinite();
  const bool has_subgridded_rows = subgrid_area.rows.IsTranslatedDefinite();
  if (has_subgridded_columns) {
    subgridded_columns_span_size_ = subgrid_area.SpanSize(kForColumns);
  }
  if (has_subgridded_rows) {
    subgridded_rows_span_size_ = subgrid_area.SpanSize(kForRows);
  }

  // TODO(kschmi) - use a collector design (similar to
  // `OrderedNamedLinesCollector`) to collect all of the lines first and then
  // do a single step of filtering and adding them to the subgrid list. Also
  // consider moving these to class methods.
  auto MergeNamedGridLinesWithParent =
      [](NamedGridLinesMap& subgrid_map, const NamedGridLinesMap& parent_map,
         GridSpan subgrid_span, bool is_opposite_direction_to_parent) -> void {
    // Update `subgrid_map` to a merged map from a parent grid or subgrid map
    // (`parent_map`). The map is a key-value store with keys as the line name
    // and the value as an array of ascending indices.
    for (const auto& [name, positions] : parent_map) {
      // TODO(kschmi) : Benchmark whether this is faster with an std::map, which
      // would eliminate the need for sorting and removing duplicates below.
      // Perf will vary based on the number of named lines defined.
      std::vector<size_t> merged_list;
      for (const size_t position : positions) {
        // Filter out parent named lines that are out of the subgrid range. Also
        // offset entries by `subgrid_start_line` before inserting them into the
        // merged map so they are all relative to offset 0. These are already in
        // ascending order so there's no need to sort.
        const uint32_t line = base::checked_cast<uint32_t>(position);
        if (subgrid_span.Contains(line)) {
          if (is_opposite_direction_to_parent) {
            merged_list.push_back(subgrid_span.EndLine() - line);
          } else {
            merged_list.push_back(line - subgrid_span.StartLine());
          }
        }
      }

      // If there's a name collision, merge the values and sort. These are from
      // the subgrid and not the parent container, so they are already relative
      // to index 0 and don't need to be offset.
      const auto existing_entry = subgrid_map.find(name);
      if (existing_entry != subgrid_map.end()) {
        merged_list.insert(merged_list.end(), existing_entry->second.begin(),
                           existing_entry->second.end());

        // TODO(kschmi): Reverse the list if `is_opposite_direction_to_parent`
        // and there was no existing entry, as it will be sorted backwards.
        std::ranges::sort(merged_list);

        // Remove any duplicated entries in the sorted list. Duplicates can
        // occur when the parent grid and the subgrid define line names with the
        // same name at the same index. It doesn't matter which one takes
        // precedence (grid vs subgrid), as long as there is only a single entry
        // per index. Without this call, there will be bugs when we need to
        // iterate over the nth entry with a given name (e.g. "a 5") - the
        // duplicate will make all entries past it off-by-one.
        const auto duplicates = std::ranges::unique(merged_list);
        merged_list.erase(duplicates.begin(), duplicates.end());
      }

      // Override the existing subgrid's line names map with the new merged
      // list for this particular line name entry. `merged_list` list can be
      // empty if all entries for a particular line name are out of the
      // subgrid range.
      if (!merged_list.empty()) {
        subgrid_map.insert_or_assign(name, std::move(merged_list));
      }
    }
  };
  auto ExpandAutoRepeatTracksFromParent =
      [](NamedGridLinesMap& subgrid_map,
         const NamedGridLinesMap& parent_auto_repeat_map,
         const mitto::ComputedGridTrackList& track_list, GridSpan subgrid_span,
         uint32_t auto_repetitions, bool is_opposite_direction_to_parent,
         bool is_nested_subgrid) -> void {
    const uint32_t auto_repeat_track_count =
        track_list.track_list.AutoRepeatTrackCount();
    const uint32_t auto_repeat_total_tracks =
        auto_repeat_track_count * auto_repetitions;
    if (auto_repeat_total_tracks == 0) {
      return;
    }

    // First, we need to offset the existing (non auto repeat) line names that
    // come after the auto repeater. This is because they were parsed without
    // knowledge of the number of repeats. Now that we know how many auto
    // repeats there are, we need to shift the existing entries by the total
    // number of auto repeat tracks. For now, skip this on nested subgrids,
    // as it will double-shift non-auto repeat lines.
    // TODO(kschmi): Properly shift line names after the insertion point for
    // nested subgrids. This should happen in `MergeNamedGridLinesWithParent`.
    // TODO(kschmi): Do we also need to do this for implicit lines?
    const uint32_t insertion_point =
        base::checked_cast<uint32_t>(track_list.auto_repeat_insertion_point);
    if (!is_nested_subgrid) {
      for (auto& [name, positions] : subgrid_map) {
        std::vector<size_t> shifted_list;
        for (const size_t position : positions) {
          if (position < insertion_point) {
            shifted_list.push_back(position);
            continue;
          }

          const uint32_t expanded_position =
              base::checked_cast<uint32_t>(position) + auto_repeat_total_tracks;

          // These have already been offset relative to index 0, so explicitly
          // do not offset by `subgrid_span` like we do below.
          if (subgrid_span.Contains(expanded_position)) {
            shifted_list.push_back(expanded_position);
          }
        }
        positions = std::move(shifted_list);
      }
      // Blink keeps the names that are left without a line, whose first line
      // GridNamedLineCollection would then read past the end of the list.
      absl::erase_if(subgrid_map,
                     [](const auto& entry) { return entry.second.empty(); });
    }

    // Now expand the auto repeaters into `subgrid_map`.
    for (const auto& [name, positions] : parent_auto_repeat_map) {
      std::vector<size_t> merged_list;
      for (const size_t position : positions) {
        // The outer loop is the number of repeats.
        for (uint32_t i = 0; i < auto_repetitions; ++i) {
          // The inner loop expands out a single repeater.
          for (uint32_t j = 0; j < auto_repeat_track_count; ++j) {
            // The expanded position always starts at the insertion point, then
            // factors in the line name index, incremented by both auto repeat
            // loops.
            uint32_t expanded_position =
                insertion_point + base::checked_cast<uint32_t>(position) + i +
                j;

            // Filter out parent named lines that are out of the subgrid range.
            // Also offset entries by `subgrid_start_line` before inserting them
            // into the merged map so they are all relative to offset 0. These
            // are already in ascending order so there's no need to sort.
            if (subgrid_span.Contains(expanded_position)) {
              if (is_opposite_direction_to_parent) {
                merged_list.push_back(subgrid_span.EndLine() -
                                      expanded_position);
              } else {
                merged_list.push_back(expanded_position -
                                      subgrid_span.StartLine());
              }
            }
          }
        }

        // If there's a name collision, merge the values and sort. These are
        // from the subgrid and not the parent, so they are already relative to
        // index 0 and don't need to be offset.
        const auto existing_entry = subgrid_map.find(name);
        if (existing_entry != subgrid_map.end()) {
          merged_list.insert(merged_list.end(), existing_entry->second.begin(),
                             existing_entry->second.end());
          // TODO(kschmi): Reverse the list if `is_opposite_direction_to_parent`
          // and there was no existing entry, as it will be sorted backwards.
          std::ranges::sort(merged_list);
        }

        // If the merged list is empty, it means that all of the entries from
        // the parent were out of the subgrid range.
        if (!merged_list.empty()) {
          subgrid_map.insert_or_assign(name, std::move(merged_list));
        }
      }
    }
  };

  // Copies each entry from `style_map` into `subgrid_map`, clamping all values
  // to be in area defined by `subgridded_columns` and `subgridded_rows`.
  auto ClampSubgridAreas = [](NamedGridAreaMap& subgrid_map,
                              const NamedGridAreaMap& style_map,
                              const GridArea& subgrid_span) {
    for (const auto& [name, area] : style_map) {
      auto clamped_area = area;

      if (subgrid_span.columns.IsTranslatedDefinite()) {
        clamped_area.columns.Intersect(
            0, static_cast<int>(subgrid_span.columns.IntegerSpan()));
      }
      if (subgrid_span.rows.IsTranslatedDefinite()) {
        clamped_area.rows.Intersect(
            0, static_cast<int>(subgrid_span.rows.IntegerSpan()));
      }
      subgrid_map.insert_or_assign(name, std::move(clamped_area));
    }
  };

  // Copies each entry from `parent` into `subgrid_map`, clamping all values
  // to be in area defined by `subgridded_columns` and `subgridded_rows`. Grid
  // areas that are out of the subgrid range are discarded, and areas that are
  // partially or fully in the subgrid area are clamped to fit within the
  // subgrid area. Areas that are defined in both the parent and subgrid map are
  // merged according to spec.
  auto MergeAndClampGridAreasWithParent =
      [](NamedGridAreaMap& subgrid_map, const NamedGridAreaMap& parent_map,
         GridArea subgrid_span, bool is_parallel_to_parent) -> void {
    const bool has_subgridded_columns =
        subgrid_span.columns.IsTranslatedDefinite();
    const bool has_subgridded_rows = subgrid_span.rows.IsTranslatedDefinite();
    for (const auto& [name, area] : parent_map) {
      auto position = area;
      DCHECK(position.columns.IsTranslatedDefinite());
      DCHECK(position.rows.IsTranslatedDefinite());

      if (!is_parallel_to_parent) {
        position.Transpose();
      }

      // "Note: If a named grid area only partially overlaps the subgrid, its
      // implicitly-assigned line names will be assigned to the first and/or
      // last line of the subgrid such that a named grid area exists
      // representing that partially overlapped area of the subgrid..."
      //
      // https://www.w3.org/TR/css-grid-2/#subgrid-area-inheritance
      //
      // Discard grid areas that don't intersect the subgrid at all.
      const bool rows_intersect =
          has_subgridded_rows && subgrid_span.rows.Intersects(position.rows);
      const bool columns_intersect =
          has_subgridded_columns &&
          subgrid_span.columns.Intersects(position.columns);
      if (!rows_intersect && !columns_intersect) {
        continue;
      }

      // At this point, the current grid area must be either fully or partially
      // within the subgrid. We can safely clamp this to the subgrid range per
      // the above quote.
      if (has_subgridded_rows) {
        position.rows.Intersect(static_cast<int>(subgrid_span.rows.StartLine()),
                                static_cast<int>(subgrid_span.rows.EndLine()));
      }
      if (has_subgridded_columns) {
        position.columns.Intersect(
            static_cast<int>(subgrid_span.columns.StartLine()),
            static_cast<int>(subgrid_span.columns.EndLine()));
      }

      // Now offset the position by the subgrid's start lines, as subgrids
      // always begin at index 0. Blink offsets by the negated unsigned line,
      // which wraps back to the line before it.
      if (has_subgridded_rows) {
        position.rows.Translate(0u - subgrid_span.rows.StartLine());
      }
      if (has_subgridded_columns) {
        position.columns.Translate(0u - subgrid_span.columns.StartLine());
      }

      const auto existing_entry = subgrid_map.find(name);
      if (existing_entry != subgrid_map.end()) {
        // Handle overlapping entries between the subgrid and parent grid by
        // taking the lesser value.
        const auto& existing_position = existing_entry->second;
        if (has_subgridded_rows) {
          position.rows.SetStart(static_cast<int>(std::min(
              position.rows.StartLine(), existing_position.rows.StartLine())));
          position.rows.SetEnd(static_cast<int>(std::min(
              position.rows.EndLine(), existing_position.rows.EndLine())));
        }
        if (has_subgridded_columns) {
          position.columns.SetStart(static_cast<int>(
              std::min(position.columns.StartLine(),
                       existing_position.columns.StartLine())));
          position.columns.SetEnd(
              static_cast<int>(std::min(position.columns.EndLine(),
                                        existing_position.columns.EndLine())));
        }
      }

      GridArea clamped_area(position.rows, position.columns);
      subgrid_map.insert_or_assign(name, clamped_area);
    }
  };
  const bool is_opposite_direction_to_parent =
      grid_style.Direction() != parent_line_resolver.style_->Direction();
  const bool is_parallel_to_parent =
      IsParallelWritingMode(grid_style.GetWritingMode(),
                            parent_line_resolver.style_->GetWritingMode());

  if (has_subgridded_columns) {
    const auto track_direction_in_parent =
        is_parallel_to_parent ? kForColumns : kForRows;
    MergeNamedGridLinesWithParent(
        *subgridded_columns_merged_explicit_grid_line_names_,
        parent_line_resolver.ExplicitNamedLinesMap(track_direction_in_parent),
        subgrid_area.columns, is_opposite_direction_to_parent);
    // TODO(kschmi): Also expand the subgrid's repeaters. Otherwise, we could
    // have issues with precedence.
    ExpandAutoRepeatTracksFromParent(
        *subgridded_columns_merged_explicit_grid_line_names_,
        parent_line_resolver.AutoRepeatLineNamesMap(track_direction_in_parent),
        parent_line_resolver.ComputedGridTrackList(track_direction_in_parent),
        subgrid_area.columns,
        parent_line_resolver.AutoRepetitions(track_direction_in_parent),
        is_opposite_direction_to_parent,
        parent_line_resolver.IsSubgridded(track_direction_in_parent));
  }
  if (has_subgridded_rows) {
    const auto track_direction_in_parent =
        is_parallel_to_parent ? kForRows : kForColumns;
    MergeNamedGridLinesWithParent(
        *subgridded_rows_merged_explicit_grid_line_names_,
        parent_line_resolver.ExplicitNamedLinesMap(track_direction_in_parent),
        subgrid_area.rows, is_opposite_direction_to_parent);
    // Expand auto repeaters from the parent into the named line map.
    // TODO(kschmi): Also expand the subgrid's repeaters. Otherwise, we could
    // have issues with precedence.
    ExpandAutoRepeatTracksFromParent(
        *subgridded_rows_merged_explicit_grid_line_names_,
        parent_line_resolver.AutoRepeatLineNamesMap(track_direction_in_parent),
        parent_line_resolver.ComputedGridTrackList(track_direction_in_parent),
        subgrid_area.rows,
        parent_line_resolver.AutoRepetitions(track_direction_in_parent),
        is_opposite_direction_to_parent,
        parent_line_resolver.IsSubgridded(track_direction_in_parent));
  }

  // If the subgrid has grid areas defined, create a merged grid areas map and
  // copy the map from style object, clamping values to the subgrid's range.
  // `is_parallel_to_parent` doesn't apply, since no parent grid is involved.
  if (const ComputedGridTemplateAreas* areas = grid_style.GridTemplateAreas()) {
    subgrid_merged_named_areas_.emplace();
    ClampSubgridAreas(*subgrid_merged_named_areas_,
                      ToNamedGridAreaMap(areas->Areas()), subgrid_area);
  }

  if (const std::optional<NamedGridAreaMap> parent_areas =
          parent_line_resolver.NamedAreasMap()) {
    // If the subgrid doesn't have any grid areas defined, emplace an empty
    // one. We still need to call `MergeAndClampGridAreasWithParent` to copy
    // and clamp the parent's map to the subgrid range.
    if (!subgrid_merged_named_areas_) {
      subgrid_merged_named_areas_.emplace();
    }
    MergeAndClampGridAreasWithParent(*subgrid_merged_named_areas_,
                                     *parent_areas, subgrid_area,
                                     is_parallel_to_parent);
  }

  // If we have a merged named grid area map, we need to generate new implicit
  // lines based on the merged map.
  if (subgrid_merged_named_areas_) {
    if (has_subgridded_columns) {
      subgridded_columns_merged_implicit_grid_line_names_ =
          CreateImplicitNamedGridLinesFromGridArea(*subgrid_merged_named_areas_,
                                                   kForColumns);
    }
    if (has_subgridded_rows) {
      subgridded_rows_merged_implicit_grid_line_names_ =
          CreateImplicitNamedGridLinesFromGridArea(*subgrid_merged_named_areas_,
                                                   kForRows);
    }
  }
}

bool GridLineResolver::operator==(const GridLineResolver& other) const {
  // This should only compare input data for placement. |style_| isn't
  // applicable since we shouldn't compare line resolvers of different nodes,
  // and the named line maps are a product of the computed style and the inputs.
  return column_auto_repetitions_ == other.column_auto_repetitions_ &&
         row_auto_repetitions_ == other.row_auto_repetitions_ &&
         subgridded_columns_span_size_ == other.subgridded_columns_span_size_ &&
         subgridded_rows_span_size_ == other.subgridded_rows_span_size_;
}

void GridLineResolver::InitialAndFinalPositionsFromStyle(
    const ComputedStyle& item_style,
    GridTrackSizingDirection track_direction,
    GridPosition& initial_position,
    GridPosition& final_position) const {
  initial_position = item_style.TrackStart(track_direction);
  final_position = item_style.TrackEnd(track_direction);

  // We must handle the placement error handling code here instead of in the
  // StyleAdjuster because we don't want to overwrite the specified values.
  if (initial_position.IsSpan() && final_position.IsSpan()) {
    final_position = GridPosition();
  }

  // If the grid item has an automatic position and a grid span for a named line
  // in a given dimension, instead treat the grid span as one.
  if (initial_position.IsAuto() && final_position.IsSpan() &&
      !final_position.NamedGridLine().empty()) {
    final_position = GridPosition(GridPosition::Type::kSpan, 1, std::nullopt);
  }
  if (final_position.IsAuto() && initial_position.IsSpan() &&
      !initial_position.NamedGridLine().empty()) {
    initial_position = GridPosition(GridPosition::Type::kSpan, 1, std::nullopt);
  }
}

uint32_t GridLineResolver::LookAheadForNamedGridLine(
    int start,
    uint32_t number_of_lines,
    uint32_t grid_last_line,
    GridNamedLineCollection& lines_collection) const {
  DCHECK(number_of_lines);

  // Only implicit lines on the search direction are assumed to have the given
  // name, so we can start to look from first line.
  // See: https://drafts.csswg.org/css-grid/#grid-placement-span-int
  uint32_t end = static_cast<uint32_t>(std::max(start, 0));

  if (!lines_collection.HasNamedLines()) {
    end = std::max(end, grid_last_line + 1);
    return end + number_of_lines - 1;
  }

  for (; number_of_lines; ++end) {
    if (end > grid_last_line || lines_collection.Contains(end)) {
      number_of_lines--;
    }
  }

  DCHECK(end);
  return end - 1;
}

int GridLineResolver::LookBackForNamedGridLine(
    int end,
    uint32_t number_of_lines,
    int grid_last_line,
    GridNamedLineCollection& lines_collection) const {
  DCHECK(number_of_lines);

  // Only implicit lines on the search direction are assumed to have the given
  // name, so we can start to look from last line.
  // See: https://drafts.csswg.org/css-grid/#grid-placement-span-int
  int start = std::min(end, grid_last_line);

  if (!lines_collection.HasNamedLines()) {
    start = std::min(start, -1);
    return start - static_cast<int>(number_of_lines) + 1;
  }

  for (; number_of_lines; --start) {
    if (start < 0 || lines_collection.Contains(static_cast<uint32_t>(start))) {
      number_of_lines--;
    }
  }

  return start + 1;
}

GridSpan GridLineResolver::DefiniteGridSpanWithNamedSpanAgainstOpposite(
    int opposite_line,
    const GridPosition& position,
    GridPositionSide side,
    int last_line,
    GridNamedLineCollection& lines_collection) const {
  int start, end;
  const int span_position = position.SpanPosition();
  if (side == kRowStartSide || side == kColumnStartSide) {
    start = LookBackForNamedGridLine(opposite_line - 1,
                                     static_cast<uint32_t>(span_position),
                                     last_line, lines_collection);
    end = opposite_line;
  } else {
    start = opposite_line;
    end = static_cast<int>(LookAheadForNamedGridLine(
        opposite_line + 1, static_cast<uint32_t>(span_position),
        static_cast<uint32_t>(last_line), lines_collection));
  }

  return GridSpan::UntranslatedDefiniteGridSpan(start, end);
}

bool GridLineResolver::IsSubgridded(
    GridTrackSizingDirection track_direction) const {
  // The merged explicit line names only exist when a direction is subgridded.
  const auto& merged_explicit_grid_line_names =
      (track_direction == kForColumns)
          ? subgridded_columns_merged_explicit_grid_line_names_
          : subgridded_rows_merged_explicit_grid_line_names_;

  return merged_explicit_grid_line_names.has_value();
}

uint32_t GridLineResolver::ExplicitGridColumnCount() const {
  if (subgridded_columns_span_size_ != kNotFound) {
    return subgridded_columns_span_size_;
  }

  uint32_t column_count = style_->TemplateTracks(kForColumns)
                              .track_list.TrackCountWithoutAutoRepeat() +
                          AutoRepeatTrackCount(kForColumns);
  if (const ComputedGridTemplateAreas* grid_template_areas =
          style_->GridTemplateAreas()) {
    column_count = std::max(
        column_count,
        base::checked_cast<uint32_t>(grid_template_areas->ColumnCount()));
  }

  return std::min<uint32_t>(column_count, kLayoutGridMaxTracks);
}

uint32_t GridLineResolver::ExplicitGridRowCount() const {
  if (subgridded_rows_span_size_ != kNotFound) {
    return subgridded_rows_span_size_;
  }

  uint32_t row_count = style_->TemplateTracks(kForRows)
                           .track_list.TrackCountWithoutAutoRepeat() +
                       AutoRepeatTrackCount(kForRows);
  if (const ComputedGridTemplateAreas* grid_template_areas =
          style_->GridTemplateAreas()) {
    row_count =
        std::max(row_count,
                 base::checked_cast<uint32_t>(grid_template_areas->RowCount()));
  }

  return std::min<uint32_t>(row_count, kLayoutGridMaxTracks);
}

uint32_t GridLineResolver::ExplicitGridTrackCount(
    GridTrackSizingDirection track_direction) const {
  return (track_direction == kForColumns) ? ExplicitGridColumnCount()
                                          : ExplicitGridRowCount();
}

uint32_t GridLineResolver::AutoRepetitions(
    GridTrackSizingDirection track_direction) const {
  return (track_direction == kForColumns) ? column_auto_repetitions_
                                          : row_auto_repetitions_;
}

uint32_t GridLineResolver::AutoRepeatTrackCount(
    GridTrackSizingDirection track_direction) const {
  return AutoRepetitions(track_direction) *
         ComputedGridTrackList(track_direction)
             .track_list.AutoRepeatTrackCount();
}

uint32_t GridLineResolver::SubgridSpanSize(
    GridTrackSizingDirection track_direction) const {
  return (track_direction == kForColumns) ? subgridded_columns_span_size_
                                          : subgridded_rows_span_size_;
}

bool GridLineResolver::HasStandaloneAxis(
    GridTrackSizingDirection track_direction) const {
  return (track_direction == kForColumns)
             ? subgridded_columns_span_size_ == kNotFound
             : subgridded_rows_span_size_ == kNotFound;
}

uint32_t GridLineResolver::ExplicitGridSizeForSide(
    GridPositionSide side) const {
  return (side == kColumnStartSide || side == kColumnEndSide)
             ? ExplicitGridColumnCount()
             : ExplicitGridRowCount();
}

GridSpan GridLineResolver::ResolveNamedGridLinePositionAgainstOppositePosition(
    int opposite_line,
    const GridPosition& position,
    GridPositionSide side) const {
  DCHECK(position.IsSpan());
  DCHECK(!position.NamedGridLine().empty());
  // Negative positions are not allowed per the specification and should have
  // been handled during parsing.
  DCHECK_GT(position.SpanPosition(), 0);

  GridTrackSizingDirection track_direction = DirectionFromSide(side);
  const auto& implicit_grid_line_names = ImplicitNamedLinesMap(track_direction);
  const auto& explicit_grid_line_names = ExplicitNamedLinesMap(track_direction);
  const auto& computed_grid_track_list = ComputedGridTrackList(track_direction);
  const auto& auto_repeat_tracks_count = AutoRepeatTrackCount(track_direction);

  uint32_t last_line = ExplicitGridSizeForSide(side);

  GridNamedLineCollection lines_collection(
      position.NamedGridLine(), track_direction, implicit_grid_line_names,
      explicit_grid_line_names, computed_grid_track_list, last_line,
      auto_repeat_tracks_count, IsSubgridded(track_direction));
  return DefiniteGridSpanWithNamedSpanAgainstOpposite(
      opposite_line, position, side, static_cast<int>(last_line),
      lines_collection);
}

static GridSpan DefiniteGridSpanWithSpanAgainstOpposite(
    int opposite_line,
    const GridPosition& position,
    GridPositionSide side) {
  const int position_offset = position.SpanPosition();
  if (side == kColumnStartSide || side == kRowStartSide) {
    return GridSpan::UntranslatedDefiniteGridSpan(
        opposite_line - position_offset, opposite_line);
  }

  return GridSpan::UntranslatedDefiniteGridSpan(
      opposite_line, opposite_line + position_offset);
}

const NamedGridLinesMap& GridLineResolver::ImplicitNamedLinesMap(
    GridTrackSizingDirection track_direction) const {
  const auto& subgrid_merged_implicit_grid_line_names =
      (track_direction == kForColumns)
          ? subgridded_columns_merged_implicit_grid_line_names_
          : subgridded_rows_merged_implicit_grid_line_names_;
  if (subgrid_merged_implicit_grid_line_names) {
    return *subgrid_merged_implicit_grid_line_names;
  }

  if (const ComputedGridTemplateAreas* grid_template_areas =
          style_->GridTemplateAreas()) {
    return (track_direction == kForColumns)
               ? grid_template_areas->ImplicitNamedGridColumnLines()
               : grid_template_areas->ImplicitNamedGridRowLines();
  }

  static const base::NoDestructor<NamedGridLinesMap> kEmpty;
  return *kEmpty;
}

const NamedGridLinesMap& GridLineResolver::ExplicitNamedLinesMap(
    GridTrackSizingDirection track_direction) const {
  const auto& subgrid_merged_grid_line_names =
      (track_direction == kForColumns)
          ? subgridded_columns_merged_explicit_grid_line_names_
          : subgridded_rows_merged_explicit_grid_line_names_;

  return subgrid_merged_grid_line_names
             ? *subgrid_merged_grid_line_names
             : ComputedGridTrackList(track_direction).named_lines;
}

std::optional<NamedGridAreaMap> GridLineResolver::NamedAreasMap() const {
  if (subgrid_merged_named_areas_) {
    return subgrid_merged_named_areas_;
  }
  if (const ComputedGridTemplateAreas* areas = style_->GridTemplateAreas()) {
    return ToNamedGridAreaMap(areas->Areas());
  }
  return std::nullopt;
}

const NamedGridLinesMap& GridLineResolver::AutoRepeatLineNamesMap(
    GridTrackSizingDirection track_direction) const {
  // Auto repeat line names always come from the style object, as they get
  // merged into the explicit line names map for subgrids.
  return ComputedGridTrackList(track_direction).auto_repeat_named_lines;
}

const mitto::ComputedGridTrackList& GridLineResolver::ComputedGridTrackList(
    GridTrackSizingDirection track_direction) const {
  return style_->TemplateTracks(track_direction);
}

GridSpan GridLineResolver::ResolveGridPositionAgainstOppositePosition(
    int opposite_line,
    const GridPosition& position,
    GridPositionSide side) const {
  if (position.IsAuto()) {
    if (side == kColumnStartSide || side == kRowStartSide) {
      return GridSpan::UntranslatedDefiniteGridSpan(opposite_line - 1,
                                                    opposite_line);
    }
    return GridSpan::UntranslatedDefiniteGridSpan(opposite_line,
                                                  opposite_line + 1);
  }

  DCHECK(position.IsSpan());
  DCHECK_GT(position.SpanPosition(), 0);

  if (!position.NamedGridLine().empty()) {
    // span 2 'c' -> we need to find the appropriate grid line before / after
    // our opposite position.
    return ResolveNamedGridLinePositionAgainstOppositePosition(opposite_line,
                                                               position, side);
  }

  return DefiniteGridSpanWithSpanAgainstOpposite(opposite_line, position, side);
}

uint32_t GridLineResolver::SpanSizeFromPositions(
    const GridPosition& initial_position,
    const GridPosition& final_position) const {
  // This method will only be used when both positions need to be resolved
  // against the opposite one.
  DCHECK(initial_position.ShouldBeResolvedAgainstOppositePosition() &&
         final_position.ShouldBeResolvedAgainstOppositePosition());

  if (initial_position.IsAuto() && final_position.IsAuto()) {
    return 1;
  }

  const GridPosition& span_position =
      initial_position.IsSpan() ? initial_position : final_position;
  DCHECK(span_position.IsSpan() && span_position.SpanPosition());
  return static_cast<uint32_t>(span_position.SpanPosition());
}

int GridLineResolver::ResolveNamedGridLinePosition(
    const GridPosition& position,
    GridPositionSide side) const {
  DCHECK(!position.NamedGridLine().empty());

  uint32_t last_line = ExplicitGridSizeForSide(side);
  GridTrackSizingDirection track_direction = DirectionFromSide(side);
  const auto& implicit_grid_line_names = ImplicitNamedLinesMap(track_direction);
  const auto& explicit_grid_line_names = ExplicitNamedLinesMap(track_direction);
  const auto& track_list = ComputedGridTrackList(track_direction);
  const auto& auto_repeat_tracks_count = AutoRepeatTrackCount(track_direction);

  GridNamedLineCollection lines_collection(
      position.NamedGridLine(), track_direction, implicit_grid_line_names,
      explicit_grid_line_names, track_list, last_line, auto_repeat_tracks_count,
      IsSubgridded(track_direction));

  if (position.IsPositive()) {
    return static_cast<int>(LookAheadForNamedGridLine(
        0, static_cast<uint32_t>(abs(position.IntegerPosition())), last_line,
        lines_collection));
  }

  return LookBackForNamedGridLine(
      static_cast<int>(last_line),
      static_cast<uint32_t>(abs(position.IntegerPosition())),
      static_cast<int>(last_line), lines_collection);
}

int GridLineResolver::ResolveGridPosition(const GridPosition& position,
                                          GridPositionSide side) const {
  auto track_direction = DirectionFromSide(side);
  const auto& auto_repeat_tracks_count = AutoRepeatTrackCount(track_direction);

  switch (position.GetType()) {
    case GridPosition::Type::kExplicit: {
      DCHECK(position.IntegerPosition());

      if (!position.NamedGridLine().empty()) {
        return ResolveNamedGridLinePosition(position, side);
      }

      // Handle <integer> explicit position.
      if (position.IsPositive()) {
        return position.IntegerPosition() - 1;
      }

      uint32_t resolved_position =
          static_cast<uint32_t>(abs(position.IntegerPosition())) - 1;
      uint32_t end_of_track = ExplicitGridSizeForSide(side);

      // As in Blink, the unsigned difference wraps to a negative line.
      return static_cast<int>(end_of_track - resolved_position);
    }
    case GridPosition::Type::kNamedArea: {
      // First attempt to match the grid area's edge to a named grid area: if
      // there is a named line with the name ''<custom-ident>-start (for
      // grid-*-start) / <custom-ident>-end'' (for grid-*-end), contributes the
      // first such line to the grid item's placement.
      std::u16string_view named_grid_line = position.NamedGridLine();
      DCHECK(!position.NamedGridLine().empty());

      uint32_t last_line = ExplicitGridSizeForSide(side);

      const auto& implicit_grid_line_names =
          ImplicitNamedLinesMap(track_direction);
      const auto& explicit_grid_line_names =
          ExplicitNamedLinesMap(track_direction);
      const auto& track_list = ComputedGridTrackList(track_direction);

      GridNamedLineCollection implicit_lines(
          ImplicitNamedGridLineForSide(named_grid_line, side), track_direction,
          implicit_grid_line_names, explicit_grid_line_names, track_list,
          last_line, auto_repeat_tracks_count, IsSubgridded(track_direction));
      if (implicit_lines.HasNamedLines()) {
        return static_cast<int>(implicit_lines.FirstPosition());
      }

      // Otherwise, if there is a named line with the specified name,
      // contributes the first such line to the grid item's placement.
      GridNamedLineCollection explicit_lines(
          named_grid_line, track_direction, implicit_grid_line_names,
          explicit_grid_line_names, track_list, last_line,
          auto_repeat_tracks_count, IsSubgridded(track_direction));
      if (explicit_lines.HasNamedLines()) {
        return static_cast<int>(explicit_lines.FirstPosition());
      }

      // If none of the above works specs mandate to assume that all the lines
      // in the implicit grid have this name.
      return static_cast<int>(last_line + 1);
    }
    case GridPosition::Type::kAuto:
    case GridPosition::Type::kSpan:
      // 'auto' and span depend on the opposite position for resolution (e.g.
      // grid-row: auto / 1 or grid-column: span 3 / "myHeader").
      NOTREACHED();
  }
  NOTREACHED();
}

GridSpan GridLineResolver::ResolveGridPositionsFromStyle(
    const ComputedStyle& item_style,
    GridTrackSizingDirection track_direction) const {
  GridPosition initial_position, final_position;
  InitialAndFinalPositionsFromStyle(item_style, track_direction,
                                    initial_position, final_position);

  const bool initial_should_be_resolved_against_opposite_position =
      initial_position.ShouldBeResolvedAgainstOppositePosition();
  const bool final_should_be_resolved_against_opposite_position =
      final_position.ShouldBeResolvedAgainstOppositePosition();

  if (initial_should_be_resolved_against_opposite_position &&
      final_should_be_resolved_against_opposite_position) {
    // We can't get our grid positions without running the auto placement
    // algorithm.
    return GridSpan::IndefiniteGridSpan(
        SpanSizeFromPositions(initial_position, final_position));
  }

  const GridPositionSide initial_side =
      (track_direction == kForColumns) ? kColumnStartSide : kRowStartSide;
  const GridPositionSide final_side =
      (track_direction == kForColumns) ? kColumnEndSide : kRowEndSide;

  if (initial_should_be_resolved_against_opposite_position) {
    // Infer the position from the final_position position ('auto / 1' or 'span
    // 2 / 3' case).
    int end_line = ResolveGridPosition(final_position, final_side);
    return ResolveGridPositionAgainstOppositePosition(
        end_line, initial_position, initial_side);
  }

  if (final_should_be_resolved_against_opposite_position) {
    // Infer our position from the initial_position position ('1 / auto' or '3 /
    // span 2' case).
    int start_line = ResolveGridPosition(initial_position, initial_side);
    return ResolveGridPositionAgainstOppositePosition(
        start_line, final_position, final_side);
  }

  int start_line = ResolveGridPosition(initial_position, initial_side);
  int end_line = ResolveGridPosition(final_position, final_side);

  if (end_line < start_line) {
    std::swap(end_line, start_line);
  } else if (end_line == start_line) {
    end_line = start_line + 1;
  }

  return GridSpan::UntranslatedDefiniteGridSpan(start_line, end_line);
}

}  // namespace mitto
