// Copyright 2020 The Chromium Authors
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
// Upstream: third_party/blink/renderer/core/style/grid_track_list.cc
// Upstream: third_party/blink/renderer/core/style/grid_track_size.h

#include "mitto/style/style_grid_types.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"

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

void GridTrackList::AddRepeater(std::vector<GridTrackSize> track_sizes,
                                RepeatType type,
                                size_t count) {
  if (track_sizes.empty() || count == 0) {
    return;
  }
  if (type == RepeatType::kAutoFill || type == RepeatType::kAutoFit) {
    has_intrinsic_sized_repeater_ = std::ranges::any_of(
        track_sizes, &GridTrackSize::IsTrackDefinitionIntrinsic);
  }
  const size_t size = track_sizes.size();
  AddLineRepeater(size, type, count);
  repeaters_.back().track_sizes = std::move(track_sizes);
}

void GridTrackList::AddLineRepeater(size_t line_count,
                                    RepeatType type,
                                    size_t count) {
  DCHECK(type == RepeatType::kInteger || count == 1);
  Repeater& repeater = repeaters_.emplace_back();
  repeater.size = line_count;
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

ComputedGridTemplateAreas::ComputedGridTemplateAreas(CssNamedGridAreaMap areas,
                                                     size_t row_count,
                                                     size_t column_count)
    : areas_(std::move(areas)),
      row_count_(row_count),
      column_count_(column_count) {}

ComputedGridTemplateAreas::~ComputedGridTemplateAreas() = default;

bool ComputedGridTemplateAreas::operator==(
    const ComputedGridTemplateAreas& other) const {
  return areas_ == other.areas_ && row_count_ == other.row_count_ &&
         column_count_ == other.column_count_;
}

}  // namespace mitto
