// Copyright 2020 The Chromium Authors
// Copyright 2023 The Chromium Authors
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
// Upstream: third_party/blink/renderer/core/style/computed_grid_template_areas.cc
// Upstream: third_party/blink/renderer/core/style/grid_track_list.cc
// Upstream: third_party/blink/renderer/core/style/grid_track_size.h

#include "mitto/style/style_grid_types.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"

namespace mitto {

GridTrackSize::GridTrackSize(Type type, Length min_breadth, Length max_breadth)
    : type_(type),
      min_breadth_(std::move(min_breadth)),
      max_breadth_(std::move(max_breadth)),
      fit_content_limit_(Length::Fixed(0)) {}

GridTrackSize::GridTrackSize(Length length)
    : GridTrackSize(Type::kLength, length, length) {}

GridTrackSize::GridTrackSize(Length min_breadth, Length max_breadth)
    : GridTrackSize(Type::kMinMax,
                    std::move(min_breadth),
                    std::move(max_breadth)) {}

// static
GridTrackSize GridTrackSize::FitContent(Length limit) {
  GridTrackSize size(Type::kFitContent, Length::Auto(), Length::Auto());
  size.fit_content_limit_ = std::move(limit);
  return size;
}

GridTrackSize::GridTrackSize(const GridTrackSize&) = default;
GridTrackSize::GridTrackSize(GridTrackSize&&) = default;
GridTrackSize& GridTrackSize::operator=(const GridTrackSize&) = default;
GridTrackSize& GridTrackSize::operator=(GridTrackSize&&) = default;
GridTrackSize::~GridTrackSize() = default;

const Length& GridTrackSize::FitContentTrackBreadth() const {
  DCHECK(IsFitContent());
  return fit_content_limit_;
}

bool GridTrackSize::IsTrackDefinitionIntrinsic() const {
  const auto is_intrinsic = [](const Length& length) {
    return length.IsAuto() || length.IsMinContent() || length.IsMaxContent();
  };
  return is_intrinsic(min_breadth_) && is_intrinsic(max_breadth_);
}

GridTrackList::Repeater::Repeater() = default;
GridTrackList::Repeater::Repeater(const Repeater&) = default;
GridTrackList::Repeater::Repeater(Repeater&&) = default;
GridTrackList::Repeater& GridTrackList::Repeater::operator=(const Repeater&) =
    default;
GridTrackList::Repeater& GridTrackList::Repeater::operator=(Repeater&&) =
    default;
GridTrackList::Repeater::~Repeater() = default;

GridTrackList::GridTrackList() = default;

GridTrackList::GridTrackList(GridTrackSize track_size) {
  AddRepeater({std::move(track_size)});
}

GridTrackList::GridTrackList(const GridTrackList&) = default;
GridTrackList::GridTrackList(GridTrackList&&) = default;
GridTrackList& GridTrackList::operator=(const GridTrackList&) = default;
GridTrackList& GridTrackList::operator=(GridTrackList&&) = default;
GridTrackList::~GridTrackList() = default;

uint32_t GridTrackList::RepeaterCount() const {
  return base::checked_cast<uint32_t>(repeaters_.size());
}

uint32_t GridTrackList::RepeatCount(uint32_t index, uint32_t auto_value) const {
  DCHECK_LT(index, RepeaterCount());
  if (index == auto_repeater_index_) {
    return auto_value;
  }
  return base::checked_cast<uint32_t>(repeaters_[index].count);
}

uint32_t GridTrackList::RepeatSize(uint32_t index) const {
  DCHECK_LT(index, RepeaterCount());
  return base::checked_cast<uint32_t>(repeaters_[index].size);
}

GridTrackList::RepeatType GridTrackList::GetRepeatType(uint32_t index) const {
  DCHECK_LT(index, RepeaterCount());
  return repeaters_[index].type;
}

const GridTrackSize& GridTrackList::RepeatTrackSize(uint32_t index,
                                                    uint32_t n) const {
  DCHECK_LT(index, RepeaterCount());
  DCHECK_LT(n, repeaters_[index].track_sizes.size());
  return repeaters_[index].track_sizes[n];
}

uint32_t GridTrackList::AutoRepeatTrackCount() const {
  return HasAutoRepeater() ? RepeatSize(auto_repeater_index_) : 0;
}

bool GridTrackList::Fits(size_t size, size_t count) const {
  // Blink counts in 32 bits, one short of its "not found".
  const size_t available = UINT32_MAX - 1 - track_count_without_auto_repeat_;
  return size <= available / count;
}

void GridTrackList::AddRepeater(std::vector<GridTrackSize> track_sizes,
                                RepeatType type,
                                size_t count) {
  if (track_sizes.empty() || count == 0) {
    return;
  }
  const size_t size = track_sizes.size();
  if (type == RepeatType::kAutoFill || type == RepeatType::kAutoFit) {
    track_count_before_auto_repeat_ = track_count_without_auto_repeat_;
    has_intrinsic_sized_repeater_ = std::ranges::any_of(
        track_sizes, &GridTrackSize::IsTrackDefinitionIntrinsic);
    if (HasAutoRepeater() || !Fits(size, 1)) {
      return;
    }
  } else {
    if (!Fits(size, count)) {
      return;
    }
    track_count_without_auto_repeat_ +=
        base::checked_cast<uint32_t>(size * count);
  }
  AddRepeaterOfSize(size, type, count);
  repeaters_.back().track_sizes = std::move(track_sizes);
}

void GridTrackList::AddLineRepeater(size_t line_count,
                                    RepeatType type,
                                    size_t count) {
  if (type == RepeatType::kAutoFill || type == RepeatType::kAutoFit) {
    if (HasAutoRepeater()) {
      return;
    }
  } else {
    // Blink counts the lines of the names that it reads outside of an
    // automatic repeater.
    non_auto_repeat_line_count_ +=
        base::checked_cast<uint32_t>(line_count * count);
  }
  AddRepeaterOfSize(line_count, type, count);
}

void GridTrackList::AddRepeaterOfSize(size_t size,
                                      RepeatType type,
                                      size_t count) {
  DCHECK(type == RepeatType::kInteger || count == 1);
  if (type == RepeatType::kAutoFill || type == RepeatType::kAutoFit) {
    auto_repeater_index_ = RepeaterCount();
  }
  Repeater& repeater = repeaters_.emplace_back();
  repeater.size = size;
  repeater.count = count;
  repeater.type = type;
}

GridPosition::GridPosition() = default;

GridPosition::GridPosition(Type type,
                           int position,
                           std::optional<std::u16string> name)
    : type_(type), position_(position), name_(std::move(name)) {
  DCHECK(type == Type::kExplicit || type == Type::kSpan);
  DCHECK_NE(position, 0);
}

GridPosition::GridPosition(std::u16string area_name)
    : type_(Type::kNamedArea), name_(std::move(area_name)) {}

int GridPosition::IntegerPosition() const {
  DCHECK_EQ(type_, Type::kExplicit);
  return position_;
}

int GridPosition::SpanPosition() const {
  DCHECK_EQ(type_, Type::kSpan);
  return position_;
}

std::u16string_view GridPosition::NamedGridLine() const {
  DCHECK_NE(type_, Type::kAuto);
  return name_ ? std::u16string_view(*name_) : std::u16string_view();
}

GridPosition::GridPosition(const GridPosition&) = default;
GridPosition::GridPosition(GridPosition&&) = default;
GridPosition& GridPosition::operator=(const GridPosition&) = default;
GridPosition& GridPosition::operator=(GridPosition&&) = default;
GridPosition::~GridPosition() = default;

ComputedGridTrackList::ComputedGridTrackList() = default;
ComputedGridTrackList::~ComputedGridTrackList() = default;

bool ComputedGridTrackList::operator==(
    const ComputedGridTrackList& other) const {
  // The other two maps have the same names, in another order.
  return track_list == other.track_list &&
         ordered_named_lines == other.ordered_named_lines &&
         auto_repeat_ordered_named_lines ==
             other.auto_repeat_ordered_named_lines &&
         auto_repeat_insertion_point == other.auto_repeat_insertion_point &&
         is_subgrid == other.is_subgrid;
}

// static
NamedGridLinesMap
ComputedGridTemplateAreas::CreateImplicitNamedGridLinesFromGridArea(
    const CssNamedGridAreaMap& areas,
    GridTrackSizingDirection direction) {
  NamedGridLinesMap named_grid_lines;
  for (const auto& [name, area] : areas) {
    const CssGridSpan& span = direction == kForRows ? area.rows : area.columns;
    std::vector<size_t>& starts = named_grid_lines[name + u"-start"];
    starts.push_back(span.start);
    std::ranges::sort(starts);
    std::vector<size_t>& ends = named_grid_lines[name + u"-end"];
    ends.push_back(span.end);
    std::ranges::sort(ends);
  }
  return named_grid_lines;
}

ComputedGridTemplateAreas::ComputedGridTemplateAreas(CssNamedGridAreaMap areas,
                                                     size_t row_count,
                                                     size_t column_count)
    : areas_(std::move(areas)),
      implicit_named_grid_row_lines_(
          CreateImplicitNamedGridLinesFromGridArea(areas_, kForRows)),
      implicit_named_grid_column_lines_(
          CreateImplicitNamedGridLinesFromGridArea(areas_, kForColumns)),
      row_count_(row_count),
      column_count_(column_count) {}

ComputedGridTemplateAreas::~ComputedGridTemplateAreas() = default;

bool ComputedGridTemplateAreas::operator==(
    const ComputedGridTemplateAreas& other) const {
  return areas_ == other.areas_ && row_count_ == other.row_count_ &&
         column_count_ == other.column_count_;
}

}  // namespace mitto
