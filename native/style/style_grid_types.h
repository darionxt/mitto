// Copyright 2023 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a style says of a grid: its tracks, its lines with their names, its
// areas and where an item lies.
//
// Upstream: third_party/blink/renderer/core/style/computed_grid_template_areas.cc
// Upstream: third_party/blink/renderer/core/style/computed_grid_template_areas.h
// Upstream: third_party/blink/renderer/core/style/computed_grid_track_list.h
// Upstream: third_party/blink/renderer/core/style/grid_enums.h
// Upstream: third_party/blink/renderer/core/style/grid_position.h
// Upstream: third_party/blink/renderer/core/style/grid_track_list.h
// Upstream: third_party/blink/renderer/core/style/grid_track_list.cc
// Upstream: third_party/blink/renderer/core/style/grid_track_size.h
// Upstream: third_party/blink/renderer/core/style/named_grid_lines_map.h
// Upstream: third_party/blink/renderer/core/style/ordered_named_grid_lines.h

#ifndef MITTO_STYLE_STYLE_GRID_TYPES_H_
#define MITTO_STYLE_STYLE_GRID_TYPES_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_grid_values.h"
#include "mitto/style/length.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

// The columns or the rows of a grid.
enum GridTrackSizingDirection { kForColumns, kForRows };

constexpr GridTrackSizingDirection OppositeDirection(
    GridTrackSizingDirection direction) {
  return direction == kForColumns ? kForRows : kForColumns;
}

// The sides of an item's area, which grid-column-start and its like set.
enum GridPositionSide {
  kColumnStartSide,
  kColumnEndSide,
  kRowStartSide,
  kRowEndSide
};

// The size of a track: a length, minmax() or fit-content().
class GridTrackSize {
 public:
  enum class Type : uint8_t { kLength, kMinMax, kFitContent };

  static GridTrackSize FitContent(Length limit);

  explicit GridTrackSize(Length length);
  GridTrackSize(Length min_breadth, Length max_breadth);
  GridTrackSize(const GridTrackSize&);
  GridTrackSize(GridTrackSize&&);
  GridTrackSize& operator=(const GridTrackSize&);
  GridTrackSize& operator=(GridTrackSize&&);
  ~GridTrackSize();

  bool operator==(const GridTrackSize&) const = default;

  Type GetType() const { return type_; }
  bool IsFitContent() const { return type_ == Type::kFitContent; }
  // Both are the length itself for a track that has only one, and auto for
  // fit-content().
  const Length& MinTrackBreadth() const { return min_breadth_; }
  const Length& MaxTrackBreadth() const { return max_breadth_; }
  const Length& FitContentTrackBreadth() const;
  const Length& MinOrFitContentTrackBreadth() const {
    return IsFitContent() ? fit_content_limit_ : min_breadth_;
  }
  const Length& MaxOrFitContentTrackBreadth() const {
    return IsFitContent() ? fit_content_limit_ : max_breadth_;
  }
  // Whether only the content says how large the track is.
  bool IsTrackDefinitionIntrinsic() const;

  // What layout asks of the breadths, as Blink's names say.
  bool IsContentSized() const {
    return min_breadth_.HasAutoOrContentOrIntrinsic() ||
           max_breadth_.HasAutoOrContentOrIntrinsic();
  }
  bool HasPercentage() const {
    if (IsFitContent()) {
      return fit_content_limit_.MayHavePercentDependence();
    }
    return min_breadth_.MayHavePercentDependence() ||
           max_breadth_.MayHavePercentDependence();
  }
  bool HasIntrinsicMinTrackBreadth() const {
    return HasMinOrMaxContentMinTrackBreadth() || HasAutoMinTrackBreadth() ||
           IsFitContent();
  }
  bool HasIntrinsicMaxTrackBreadth() const {
    return HasMinOrMaxContentMaxTrackBreadth() || HasAutoMaxTrackBreadth() ||
           IsFitContent();
  }
  bool HasMinOrMaxContentMinTrackBreadth() const {
    return HasMaxContentMinTrackBreadth() || HasMinContentMinTrackBreadth();
  }
  bool HasAutoMaxTrackBreadth() const { return max_breadth_.IsAuto(); }
  bool HasAutoMinTrackBreadth() const { return min_breadth_.IsAuto(); }
  bool HasMaxContentMinTrackBreadth() const {
    return min_breadth_.IsMaxContent();
  }
  bool HasMinContentMinTrackBreadth() const {
    return min_breadth_.IsMinContent();
  }
  bool HasMinOrMaxContentMaxTrackBreadth() const {
    return HasMaxContentMaxTrackBreadth() || HasMinContentMaxTrackBreadth();
  }
  bool HasMaxContentMaxTrackBreadth() const {
    return max_breadth_.IsMaxContent();
  }
  bool HasMaxContentOrAutoMaxTrackBreadth() const {
    return HasMaxContentMaxTrackBreadth() || HasAutoMaxTrackBreadth();
  }
  bool HasMinContentMaxTrackBreadth() const {
    return max_breadth_.IsMinContent();
  }
  bool HasMaxContentMinTrackBreadthAndMaxContentMaxTrackBreadth() const {
    return HasMaxContentMinTrackBreadth() && HasMaxContentMaxTrackBreadth();
  }
  bool HasAutoOrMinContentMinTrackBreadthAndIntrinsicMaxTrackBreadth() const {
    return (HasMinContentMinTrackBreadth() || HasAutoMinTrackBreadth()) &&
           HasIntrinsicMaxTrackBreadth();
  }
  bool HasFixedMinTrackBreadth() const {
    return min_breadth_.HasOnlyFixedAndPercent();
  }
  bool HasFixedMaxTrackBreadth() const {
    return max_breadth_.HasOnlyFixedAndPercent();
  }
  bool HasFlexMinTrackBreadth() const { return min_breadth_.IsFlex(); }
  bool HasFlexMaxTrackBreadth() const { return max_breadth_.IsFlex(); }
  bool IsDefinite() const {
    return HasFixedMinTrackBreadth() && HasFixedMaxTrackBreadth() &&
           min_breadth_ == max_breadth_;
  }

 private:
  GridTrackSize(Type type, Length min_breadth, Length max_breadth);

  Type type_;
  Length min_breadth_;
  Length max_breadth_;
  Length fit_content_limit_;
};

// The sizes of tracks, in the parts that the value writes them in: alone, or in
// repeat().
class GridTrackList {
 public:
  enum class RepeatType : uint8_t { kNoRepeat, kAutoFill, kAutoFit, kInteger };

  struct Repeater {
    // Empty for an axis of a subgrid, whose tracks are the parent's.
    std::vector<GridTrackSize> track_sizes;
    // How many tracks repeat, or in a subgrid how many lines.
    size_t size = 0;
    // 1 for a repeater that is not of the type kInteger.
    size_t count = 1;
    RepeatType type = RepeatType::kNoRepeat;

    Repeater();
    Repeater(const Repeater&);
    Repeater(Repeater&&);
    Repeater& operator=(const Repeater&);
    Repeater& operator=(Repeater&&);
    ~Repeater();

    bool operator==(const Repeater&) const = default;
  };

  GridTrackList();
  // One track.
  explicit GridTrackList(GridTrackSize track_size);
  GridTrackList(const GridTrackList&);
  GridTrackList(GridTrackList&&);
  GridTrackList& operator=(const GridTrackList&);
  GridTrackList& operator=(GridTrackList&&);
  ~GridTrackList();

  bool operator==(const GridTrackList&) const = default;

  const std::vector<Repeater>& Repeaters() const { return repeaters_; }
  // Whether it repeats, as often as it fits, a track that the content sizes.
  bool HasIntrinsicSizedRepeater() const {
    return has_intrinsic_sized_repeater_;
  }

  // What layout reads of the repeaters, by their index, as Blink's names say.
  // The count of a repeat(auto-fill, ...) or repeat(auto-fit, ...) is
  // `auto_value`, which layout works out.
  uint32_t RepeaterCount() const;
  uint32_t RepeatCount(uint32_t index, uint32_t auto_value) const;
  uint32_t RepeatSize(uint32_t index) const;
  RepeatType GetRepeatType(uint32_t index) const;
  const GridTrackSize& RepeatTrackSize(uint32_t index, uint32_t n) const;
  // The tracks of the repeaters but the automatic one.
  uint32_t TrackCountWithoutAutoRepeat() const {
    return track_count_without_auto_repeat_;
  }
  // Those before the automatic repeater.
  uint32_t TrackCountBeforeAutoRepeat() const {
    return track_count_before_auto_repeat_;
  }
  // How many tracks the automatic repeater repeats, or 0 with none.
  uint32_t AutoRepeatTrackCount() const;
  uint32_t AutoRepeatTrackIndex() const { return auto_repeater_index_; }
  // In a subgrid, the lines of the repeaters but the automatic one.
  uint32_t NonAutoRepeatLineCount() const {
    return non_auto_repeat_line_count_;
  }
  bool HasAutoRepeater() const {
    return auto_repeater_index_ != kNoAutoRepeater;
  }

  void AddRepeater(std::vector<GridTrackSize> track_sizes,
                   RepeatType type = RepeatType::kNoRepeat,
                   size_t count = 1);
  // In a subgrid.
  void AddLineRepeater(size_t line_count,
                       RepeatType type = RepeatType::kNoRepeat,
                       size_t count = 1);

 private:
  static constexpr uint32_t kNoAutoRepeater = UINT32_MAX;

  // Whether `size` tracks or lines, `count` times, still fit in the count of
  // tracks, as Blink checks.
  bool Fits(size_t size, size_t count) const;
  void AddRepeaterOfSize(size_t size, RepeatType type, size_t count);

  std::vector<Repeater> repeaters_;
  uint32_t auto_repeater_index_ = kNoAutoRepeater;
  uint32_t track_count_without_auto_repeat_ = 0;
  uint32_t track_count_before_auto_repeat_ = 0;
  uint32_t non_auto_repeat_line_count_ = 0;
  bool has_intrinsic_sized_repeater_ = false;
};

// grid-row-start and its like.
class GridPosition {
 public:
  enum class Type : uint8_t {
    kAuto,
    // A line, by its number among those with a name or among all.
    kExplicit,
    kSpan,
    // One name alone, which is an area's or a line's.
    kNamedArea,
  };

  // auto.
  GridPosition();
  // `position` is the number of the line or of those to span, and not 0.
  GridPosition(Type type, int position, std::optional<std::u16string> name);
  explicit GridPosition(std::u16string area_name);
  GridPosition(const GridPosition&);
  GridPosition(GridPosition&&);
  GridPosition& operator=(const GridPosition&);
  GridPosition& operator=(GridPosition&&);
  ~GridPosition();

  bool operator==(const GridPosition&) const = default;

  Type GetType() const { return type_; }
  int Position() const { return position_; }
  const std::optional<std::u16string>& Name() const { return name_; }

  // As Blink's names say.
  bool IsAuto() const { return type_ == Type::kAuto; }
  bool IsSpan() const { return type_ == Type::kSpan; }
  bool IsNamedGridArea() const { return type_ == Type::kNamedArea; }
  bool IsPositive() const { return IntegerPosition() > 0; }
  int IntegerPosition() const;
  int SpanPosition() const;
  // The name of a line or an area, and empty for none.
  std::u16string_view NamedGridLine() const;
  bool ShouldBeResolvedAgainstOppositePosition() const {
    return IsAuto() || IsSpan();
  }

 private:
  Type type_ = Type::kAuto;
  int position_ = 0;
  std::optional<std::u16string> name_;
};

// The numbers of the lines with each name.
using NamedGridLinesMap =
    absl::flat_hash_map<std::u16string, std::vector<size_t>>;

struct NamedGridLine {
  std::u16string name;
  // Whether the name is in a repeat() with a number, and in what it repeats
  // first.
  bool is_in_repeat = false;
  bool is_first_repeat = false;

  bool operator==(const NamedGridLine&) const = default;
};

// The names of each line, in the order of the value.
using OrderedNamedGridLines =
    absl::flat_hash_map<size_t, std::vector<NamedGridLine>>;

// grid-template-columns or grid-template-rows, but for none.
//
// It counts lines as if a repeat(auto-fill, ...) were a single track. The lines
// within that count from 0 on their own.
struct ComputedGridTrackList : base::RefCounted<ComputedGridTrackList> {
  ComputedGridTrackList();
  ComputedGridTrackList(const ComputedGridTrackList&) = delete;
  ComputedGridTrackList& operator=(const ComputedGridTrackList&) = delete;

  bool operator==(const ComputedGridTrackList& other) const;

  GridTrackList track_list;
  NamedGridLinesMap named_lines;
  OrderedNamedGridLines ordered_named_lines;
  NamedGridLinesMap auto_repeat_named_lines;
  OrderedNamedGridLines auto_repeat_ordered_named_lines;
  // The line where a repeat(auto-fill, ...) starts.
  size_t auto_repeat_insertion_point = 0;
  bool is_subgrid = false;

 private:
  friend class base::RefCounted<ComputedGridTrackList>;
  ~ComputedGridTrackList();
};

// grid-template-areas, but for none.
class ComputedGridTemplateAreas
    : public base::RefCounted<ComputedGridTemplateAreas> {
 public:
  ComputedGridTemplateAreas(CssNamedGridAreaMap areas,
                            size_t row_count,
                            size_t column_count);
  ComputedGridTemplateAreas(const ComputedGridTemplateAreas&) = delete;
  ComputedGridTemplateAreas& operator=(const ComputedGridTemplateAreas&) =
      delete;

  bool operator==(const ComputedGridTemplateAreas& other) const;

  const CssNamedGridAreaMap& Areas() const { return areas_; }
  size_t RowCount() const { return row_count_; }
  size_t ColumnCount() const { return column_count_; }
  // The lines that the areas name, such as a-start and a-end for an area a.
  const NamedGridLinesMap& ImplicitNamedGridRowLines() const {
    return implicit_named_grid_row_lines_;
  }
  const NamedGridLinesMap& ImplicitNamedGridColumnLines() const {
    return implicit_named_grid_column_lines_;
  }

 private:
  friend class base::RefCounted<ComputedGridTemplateAreas>;
  ~ComputedGridTemplateAreas();

  static NamedGridLinesMap CreateImplicitNamedGridLinesFromGridArea(
      const CssNamedGridAreaMap& areas,
      GridTrackSizingDirection direction);

  const CssNamedGridAreaMap areas_;
  // Equality need not compare these, which come from `areas_`.
  const NamedGridLinesMap implicit_named_grid_row_lines_;
  const NamedGridLinesMap implicit_named_grid_column_lines_;
  const size_t row_count_;
  const size_t column_count_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_GRID_TYPES_H_
