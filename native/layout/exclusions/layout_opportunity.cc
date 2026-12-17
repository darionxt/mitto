// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/exclusions/layout_opportunity.h"

#include <utility>

#include "base/check.h"

namespace mitto {

LayoutOpportunity::LayoutOpportunity()
    : rect(BfcOffset(LayoutUnit::Min(), LayoutUnit::Min()),
           BfcOffset(LayoutUnit::Max(), LayoutUnit::Max())) {}

LayoutOpportunity::LayoutOpportunity(
    const BfcRect& rect,
    scoped_refptr<const ShapeExclusions> shape_exclusions)
    : rect(rect), shape_exclusions(std::move(shape_exclusions)) {}

LayoutOpportunity::LayoutOpportunity(const LayoutOpportunity&) = default;
LayoutOpportunity::LayoutOpportunity(LayoutOpportunity&&) noexcept = default;
LayoutOpportunity& LayoutOpportunity::operator=(const LayoutOpportunity&) =
    default;
LayoutOpportunity& LayoutOpportunity::operator=(LayoutOpportunity&&) noexcept =
    default;
LayoutOpportunity::~LayoutOpportunity() = default;

bool LayoutOpportunity::IsBlockDeltaBelowShapes(LayoutUnit block_delta) const {
  DCHECK(shape_exclusions);

  for (const auto& exclusion : shape_exclusions->line_left_shapes) {
    if (rect.BlockStartOffset() + block_delta <
        exclusion->rect.BlockEndOffset()) {
      return false;
    }
  }

  for (const auto& exclusion : shape_exclusions->line_right_shapes) {
    if (rect.BlockStartOffset() + block_delta <
        exclusion->rect.BlockEndOffset()) {
      return false;
    }
  }

  return true;
}

}  // namespace mitto
