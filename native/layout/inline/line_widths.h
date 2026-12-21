// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The widths of the lines of a simple block, before its lines are laid out:
// those beside a float, and those below it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_widths.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_widths.cc

#ifndef MITTO_LAYOUT_INLINE_LINE_WIDTHS_H_
#define MITTO_LAYOUT_INLINE_LINE_WIDTHS_H_

#include <stdint.h>

#include "base/containers/span.h"
#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class InlineBreakToken;
class InlineNode;
struct LayoutOpportunity;

//
// This class computes the line width of each line for _simple_ nodes without
// actually laying them out.
//
class LineWidths {
  CPPGC_STACK_ALLOCATED();

 public:
  LineWidths() = default;
  // Construct with the given `width`, without any exclusions.
  explicit LineWidths(LayoutUnit width) : default_width_(width) {}

  LayoutUnit Default() const { return default_width_; }
  bool HasExclusions() const { return num_excluded_lines_; }

  // Returns the width of a line. The `index` is 0-based line index.
  LayoutUnit operator[](uint32_t index) const {
    if (index < num_excluded_lines_) [[unlikely]] {
      return excluded_width_;
    }
    return default_width_;
  }

  // Compute the line widths. Returns `false` if the `node` is not _simple_.
  bool Set(const InlineNode& node,
           base::span<const LayoutOpportunity> opportunities,
           const InlineBreakToken* break_token = nullptr);

 private:
  LayoutUnit default_width_;
  LayoutUnit excluded_width_;
  uint32_t num_excluded_lines_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_WIDTHS_H_
