// Copyright 2017 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A float that is laid out and has its place. A line keeps one in the results
// of its items, so it can live on the heap.
//
// Upstream: third_party/blink/renderer/core/layout/positioned_float.h
// Upstream: third_party/blink/renderer/core/layout/positioned_float.cc

#ifndef MITTO_LAYOUT_POSITIONED_FLOAT_H_
#define MITTO_LAYOUT_POSITIONED_FLOAT_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BlockBreakToken;
class LayoutResult;

struct PositionedFloat {
  CPPGC_DISALLOW_NEW();

 public:
  PositionedFloat() = default;
  PositionedFloat(const LayoutResult* layout_result,
                  const BlockBreakToken* break_before_token,
                  const BfcOffset& bfc_offset,
                  LayoutUnit tallest_unbreakable_block_size,
                  LayoutUnit minimum_space_shortage)
      : layout_result(layout_result),
        break_before_token(break_before_token),
        bfc_offset(bfc_offset),
        tallest_unbreakable_block_size(tallest_unbreakable_block_size),
        minimum_space_shortage(minimum_space_shortage) {}

  void Trace(cppgc::Visitor* visitor) const;

  // Where to go on with the float in the next fragmentainer, if it broke before
  // or inside.
  const BlockBreakToken* BreakToken() const;

  cppgc::Member<const LayoutResult> layout_result;
  cppgc::Member<const BlockBreakToken> break_before_token;
  // Where its border box starts.
  BfcOffset bfc_offset;
  LayoutUnit tallest_unbreakable_block_size;
  LayoutUnit minimum_space_shortage;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_POSITIONED_FLOAT_H_
