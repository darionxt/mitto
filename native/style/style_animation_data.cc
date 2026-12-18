// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_animation_data.h"

#include <algorithm>
#include <utility>

#include "base/memory/values_equivalent.h"

namespace mitto {

StyleAnimationData::StyleAnimationData(Values values)
    : values_(std::move(values)) {}

StyleAnimationData::~StyleAnimationData() = default;

// static
scoped_refptr<const StyleAnimationData> StyleAnimationData::With(
    const StyleAnimationData* data,
    Part part,
    scoped_refptr<const CssValue> value) {
  if (!data && !value) {
    return nullptr;
  }
  Values values = data ? data->values_ : Values();
  values[static_cast<size_t>(part)] = std::move(value);
  return base::WrapRefCounted(new StyleAnimationData(std::move(values)));
}

scoped_refptr<const StyleAnimationData> StyleAnimationData::WithInherited(
    const StyleAnimationData* data,
    Part part,
    const StyleAnimationData* parent_data) {
  if (!parent_data) {
    return With(data, part, /*value=*/nullptr);
  }
  Values values = data ? data->values_ : Values();
  values[static_cast<size_t>(part)] =
      parent_data->values_[static_cast<size_t>(part)];
  return base::WrapRefCounted(new StyleAnimationData(std::move(values)));
}

bool StyleAnimationData::operator==(const StyleAnimationData& other) const {
  return std::ranges::equal(values_, other.values_,
                            [](const auto& a, const auto& b) {
                              return base::ValuesEquivalent(a, b);
                            });
}

}  // namespace mitto
