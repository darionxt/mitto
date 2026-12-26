// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// `text-align: justify`: the space a line has left, shared among the places in
// its text that take it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/justification_utils.h
// Upstream: third_party/blink/renderer/core/layout/inline/justification_utils.cc

#ifndef MITTO_LAYOUT_INLINE_JUSTIFICATION_UTILS_H_
#define MITTO_LAYOUT_INLINE_JUSTIFICATION_UTILS_H_

#include <optional>

#include "base/containers/span.h"
#include "mitto/geometry/layout_unit.h"

namespace mitto {

class LineInfo;
struct LogicalLineItem;

enum class JustificationTarget {
  kNormal,
  // Blink only allows word spacing anywhere in it, which it has already.
  kSvgText,
  kRubyBase,
  kRubyText,
};

// Justifies the items of `line_info` by `space`. Returns the inset of a ruby
// base or text, which is zero for other lines, or nullopt if the line cannot be
// justified, and aligns to the start then.
std::optional<LayoutUnit> ApplyJustification(LayoutUnit space,
                                             JustificationTarget target,
                                             LineInfo* line_info);

// Computes the inset of a ruby base that `space` is left for, without a change
// to it. `line_info.IsRubyBase()` must be true.
std::optional<LayoutUnit> ComputeRubyBaseInset(LayoutUnit space,
                                               const LineInfo& line_info);

// Adds space to a part of a line, before its first glyph or box and after its
// last. This works only for ruby bases and ruby texts, and is false if the part
// has nothing that takes the space.
bool ApplyLeftAndRightExpansion(LayoutUnit left_expansion,
                                LayoutUnit right_expansion,
                                base::span<LogicalLineItem> items);

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_JUSTIFICATION_UTILS_H_
