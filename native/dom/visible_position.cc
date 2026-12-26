// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Portions Copyright (c) 2011 Motorola Mobility, Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/editing/visible_position.cc

#include "mitto/dom/visible_position.h"

#include <type_traits>

#include "mitto/dom/compare_positions.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/inline/inline_caret_position.h"

namespace mitto {

namespace {

PositionInFlatTreeWithAffinity InFlatTree(
    const PositionInFlatTreeWithAffinity& position) {
  return position;
}

PositionInFlatTreeWithAffinity InFlatTree(
    const PositionWithAffinity& position) {
  return ToPositionInFlatTree(position);
}

template <typename Strategy>
PositionWithAffinityTemplate<Strategy> FromFlatTree(
    const PositionInFlatTreeWithAffinity& position) {
  if constexpr (std::is_same_v<Strategy, EditingInFlatTreeStrategy>) {
    return position;
  } else {
    return ToPositionInDomTree(position);
  }
}

bool InDifferentLinesOfSameInlineFormattingContext(
    const PositionInFlatTreeWithAffinity& position1,
    const PositionInFlatTreeWithAffinity& position2) {
  const LayoutBlockFlow* const block =
      InlineFormattingContextOf(ToPositionInDomTree(position1.GetPosition()));
  return block &&
         block == InlineFormattingContextOf(
                      ToPositionInDomTree(position2.GetPosition())) &&
         !InSameLine(position1, position2);
}

// Where the canonical position of `position` is on a line before its own, the
// start of its own, or else null.
PositionInFlatTreeWithAffinity StartOfLineAfterCanonicalPosition(
    const PositionInFlatTreeWithAffinity& position,
    const PositionInFlatTreeWithAffinity& canonical_position) {
  if (position.IsNull() || canonical_position.IsNull() ||
      ComparePositions(canonical_position.GetPosition(),
                       position.GetPosition()) >= 0 ||
      !InDifferentLinesOfSameInlineFormattingContext(position,
                                                     canonical_position)) {
    return PositionInFlatTreeWithAffinity();
  }
  return StartOfLine(position);
}

template <typename Strategy>
PositionWithAffinityTemplate<Strategy> CreateVisiblePositionAlgorithm(
    const PositionWithAffinityTemplate<Strategy>& position) {
  const PositionTemplate<Strategy> canonical_position =
      CanonicalPositionOf(position.GetPosition());
  if (canonical_position.IsNull()) {
    return PositionWithAffinityTemplate<Strategy>();
  }
  const PositionWithAffinityTemplate<Strategy> downstream_position(
      canonical_position, TextAffinity::kDownstream);
  if (position.Affinity() == TextAffinity::kDownstream) {
    // Fast path for common cases.
    if (position == downstream_position) {
      return downstream_position;
    }

    // If the canonical position went into a previous line of the same inline
    // formatting context, use the start of the current line instead.
    const PositionInFlatTreeWithAffinity start_of_line =
        StartOfLineAfterCanonicalPosition(InFlatTree(position),
                                          InFlatTree(downstream_position));
    return start_of_line.IsNotNull() ? FromFlatTree<Strategy>(start_of_line)
                                     : downstream_position;
  }

  // When not at a line wrap, make sure to end up with downstream affinity.
  const PositionWithAffinityTemplate<Strategy> upstream_position(
      canonical_position, TextAffinity::kUpstream);
  return InSameLine(InFlatTree(downstream_position),
                    InFlatTree(upstream_position))
             ? downstream_position
             : upstream_position;
}

}  // namespace

PositionWithAffinity CreateVisiblePosition(
    const PositionWithAffinity& position) {
  return CreateVisiblePositionAlgorithm(position);
}

PositionInFlatTreeWithAffinity CreateVisiblePosition(
    const PositionInFlatTreeWithAffinity& position) {
  return CreateVisiblePositionAlgorithm(position);
}

PositionWithAffinity CreateVisiblePosition(const Position& position,
                                           TextAffinity affinity) {
  return CreateVisiblePosition(PositionWithAffinity(position, affinity));
}

PositionInFlatTreeWithAffinity CreateVisiblePosition(
    const PositionInFlatTree& position,
    TextAffinity affinity) {
  return CreateVisiblePosition(
      PositionInFlatTreeWithAffinity(position, affinity));
}

}  // namespace mitto
