// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How `text-wrap: balance` narrows a paragraph where the score line breaker
// can't break it: the least width that keeps its number of lines.
//
// Upstream: third_party/blink/renderer/core/layout/inline/paragraph_line_breaker.h
// Upstream: third_party/blink/renderer/core/layout/inline/paragraph_line_breaker.cc

#ifndef MITTO_LAYOUT_INLINE_PARAGRAPH_LINE_BREAKER_H_
#define MITTO_LAYOUT_INLINE_PARAGRAPH_LINE_BREAKER_H_

#include <optional>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

class ConstraintSpace;
class InlineNode;
struct LineLayoutOpportunity;

class ParagraphLineBreaker {
 public:
  static std::optional<LayoutUnit> AttemptParagraphBalancing(
      const InlineNode& node,
      const ConstraintSpace& space,
      const LineLayoutOpportunity& line_opportunity);
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_PARAGRAPH_LINE_BREAKER_H_
