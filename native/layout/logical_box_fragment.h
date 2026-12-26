// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A box fragment as its container sees it, with the baselines that the
// container aligns it by.
//
// Upstream: third_party/blink/renderer/core/layout/logical_box_fragment.h
// Upstream: third_party/blink/renderer/core/layout/logical_box_fragment.cc

#ifndef MITTO_LAYOUT_LOGICAL_BOX_FRAGMENT_H_
#define MITTO_LAYOUT_LOGICAL_BOX_FRAGMENT_H_

#include <algorithm>
#include <optional>

#include "mitto/fonts/font_baseline.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

class LogicalBoxFragment final : public LogicalFragment {
 public:
  LogicalBoxFragment(WritingDirectionMode writing_direction,
                     const PhysicalBoxFragment& physical_fragment)
      : LogicalFragment(writing_direction, physical_fragment) {}

  const PhysicalBoxFragment& GetPhysicalBoxFragment() const {
    return To<PhysicalBoxFragment>(physical_fragment_);
  }

  bool IsWritingModeEqual() const {
    return writing_direction_.GetWritingMode() ==
           physical_fragment_.Style().GetWritingMode();
  }

  static LayoutUnit SynthesizedBaseline(FontBaseline baseline_type,
                                        bool is_flipped_lines,
                                        LayoutUnit block_size) {
    if (baseline_type == kAlphabeticBaseline)
      return is_flipped_lines ? LayoutUnit() : block_size;

    return block_size / 2;
  }

  std::optional<LayoutUnit> FirstBaseline() const {
    if (!IsWritingModeEqual())
      return std::nullopt;

    auto baseline = GetPhysicalBoxFragment().FirstBaseline();
    if (baseline && physical_fragment_.IsScrollContainer())
      baseline = std::max(LayoutUnit(), std::min(*baseline, BlockSize()));

    return baseline;
  }

  LayoutUnit FirstBaselineOrSynthesize(FontBaseline baseline_type) const {
    if (auto first_baseline = FirstBaseline())
      return *first_baseline;

    return SynthesizedBaseline(
        baseline_type, writing_direction_.IsFlippedLines(), BlockSize());
  }

  std::optional<LayoutUnit> LastBaseline() const {
    if (!IsWritingModeEqual())
      return std::nullopt;

    auto baseline = GetPhysicalBoxFragment().LastBaseline();
    if (baseline && physical_fragment_.IsScrollContainer())
      baseline = std::max(LayoutUnit(), std::min(*baseline, BlockSize()));

    return baseline;
  }

  LayoutUnit LastBaselineOrSynthesize(FontBaseline baseline_type) const {
    if (auto last_baseline = LastBaseline())
      return *last_baseline;

    return SynthesizedBaseline(
        baseline_type, writing_direction_.IsFlippedLines(), BlockSize());
  }

  // The block-offset of the end of the scrollable overflow, which is in this
  // fragment's coordinates.
  LayoutUnit BlockEndScrollableOverflow() const;

  // Compute baseline metrics (ascent/descent) for this box.
  //
  // This will synthesize baseline metrics if no baseline is available.
  FontHeight BaselineMetrics(const LineBoxStrut& margins,
                             FontBaseline baseline_type) const;

  BoxStrut Borders() const {
    return GetPhysicalBoxFragment().Borders().ConvertToLogical(
        writing_direction_);
  }
  BoxStrut Scrollbar() const {
    return GetPhysicalBoxFragment().Scrollbar().ConvertToLogical(
        writing_direction_);
  }
  BoxStrut Padding() const {
    return GetPhysicalBoxFragment().Padding().ConvertToLogical(
        writing_direction_);
  }
  BoxStrut BoxDecorations() const {
    return Borders() + Scrollbar() + Padding();
  }

  bool HasDescendantsForTablePart() const {
    return GetPhysicalBoxFragment().HasDescendantsForTablePart();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LOGICAL_BOX_FRAGMENT_H_
