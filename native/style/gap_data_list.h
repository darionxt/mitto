// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a style says of the rules in the gaps of a grid, a flex container or
// columns: a color, a style or a width for each gap in turn.
//
// Upstream: third_party/blink/renderer/core/style/gap_data_list.h

#ifndef MITTO_STYLE_GAP_DATA_LIST_H_
#define MITTO_STYLE_GAP_DATA_LIST_H_

#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"

namespace mitto {

template <typename T>
class GapDataList {
 public:
  struct Repeater {
    std::vector<T> values;
    // Nullopt for repeat(auto, ...).
    std::optional<int> count;

    bool operator==(const Repeater&) const = default;
  };
  using Item = std::variant<T, Repeater>;

  explicit GapDataList(T value) { items_.emplace_back(std::move(value)); }
  explicit GapDataList(std::vector<Item> items) : items_(std::move(items)) {
    CHECK(!items_.empty());
  }

  bool operator==(const GapDataList&) const = default;

  const std::vector<Item>& Items() const { return items_; }

 private:
  std::vector<Item> items_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_GAP_DATA_LIST_H_
