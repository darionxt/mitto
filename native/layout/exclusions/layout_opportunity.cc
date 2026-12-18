// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/exclusions/layout_opportunity.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "mitto/layout/constraint_space.h"

namespace mitto {

namespace {

// Returns if the given line block-size and offset intersects with the given
// exclusion.
bool IntersectsExclusion(const ExclusionArea& exclusion,
                         LayoutUnit bfc_block_offset,
                         LayoutUnit line_block_size) {
  return bfc_block_offset < exclusion.rect.BlockEndOffset() &&
         bfc_block_offset + line_block_size > exclusion.rect.BlockStartOffset();
}

}  // namespace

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

LayoutUnit LayoutOpportunity::ComputeLineLeftOffset(
    const ConstraintSpace& space,
    LayoutUnit line_block_size,
    LayoutUnit block_delta) const {
  if (!shape_exclusions || shape_exclusions->line_left_shapes.empty()) {
    return rect.LineStartOffset();
  }

  const LayoutUnit bfc_block_offset = rect.BlockStartOffset() + block_delta;

  // Step through each exclusion and re-build the line_left_offset. Without
  // shapes this would be the same as the opportunity offset.
  //
  // We rebuild this offset from the line-left end, checking each exclusion and
  // increasing the line_left when an exclusion intersects.
  //
  // An exclusion with a shape counts with its whole margin box still.
  LayoutUnit line_left = space.GetBfcOffset().line_offset;
  for (const auto& exclusion : shape_exclusions->line_left_shapes) {
    if (IntersectsExclusion(*exclusion, bfc_block_offset, line_block_size)) {
      line_left = std::max(line_left, exclusion->rect.LineEndOffset());
    }
  }

  return std::min(line_left, rect.LineEndOffset());
}

LayoutUnit LayoutOpportunity::ComputeLineRightOffset(
    const ConstraintSpace& space,
    LayoutUnit line_block_size,
    LayoutUnit block_delta) const {
  if (!shape_exclusions || shape_exclusions->line_right_shapes.empty()) {
    return rect.LineEndOffset();
  }

  const LayoutUnit bfc_block_offset = rect.BlockStartOffset() + block_delta;

  // The same from the line-right end, reducing the line_right.
  LayoutUnit line_right =
      space.GetBfcOffset().line_offset + space.AvailableSize().inline_size;
  for (const auto& exclusion : shape_exclusions->line_right_shapes) {
    if (IntersectsExclusion(*exclusion, bfc_block_offset, line_block_size)) {
      line_right = std::min(line_right, exclusion->rect.LineStartOffset());
    }
  }

  return std::max(line_right, rect.LineStartOffset());
}

LineLayoutOpportunity LayoutOpportunity::ComputeLineLayoutOpportunity(
    const ConstraintSpace& space,
    LayoutUnit line_block_size,
    LayoutUnit block_delta) const {
  LayoutUnit line_left =
      ComputeLineLeftOffset(space, line_block_size, block_delta);
  LayoutUnit line_right =
      ComputeLineRightOffset(space, line_block_size, block_delta);

  // Clamp the non-dominant side to the available space, then clamp using the
  // other side to ensure we don't have a negative size (this may end up
  // pushing the opportunity outside the available space again).
  if (space.Direction() == TextDirection::kLtr) {
    const LayoutUnit available_line_right =
        space.GetBfcOffset().line_offset + space.AvailableSize().inline_size;
    line_right =
        std::max(std::min(line_right, available_line_right), line_left);
  } else {
    const LayoutUnit available_line_left = space.GetBfcOffset().line_offset;
    line_left = std::min(std::max(line_left, available_line_left), line_right);
  }

  return LineLayoutOpportunity(
      line_left, line_right, rect.LineStartOffset(), rect.LineEndOffset(),
      rect.BlockStartOffset() + block_delta, line_block_size);
}

}  // namespace mitto
