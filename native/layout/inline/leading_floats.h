// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The floats at the start of a block of lines, which are placed before its
// first line.
//
// Upstream: third_party/blink/renderer/core/layout/inline/leading_floats.h

#ifndef MITTO_LAYOUT_INLINE_LEADING_FLOATS_H_
#define MITTO_LAYOUT_INLINE_LEADING_FLOATS_H_

#include <stdint.h>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/positioned_float.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

struct LeadingFloat {
  CPPGC_DISALLOW_NEW();

 public:
  LeadingFloat() = default;
  LeadingFloat(const PositionedFloat& positioned_float,
               const InlineBreakToken* parallel_flow_break_token)
      : positioned_float(positioned_float),
        parallel_flow_break_token(parallel_flow_break_token) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(positioned_float);
    visitor->Trace(parallel_flow_break_token);
  }

  PositionedFloat positioned_float;
  // Set if the float broke before or inside.
  cppgc::Member<const InlineBreakToken> parallel_flow_break_token;
};

// Floats at the beginning of the line, which are placed before the line.
class LeadingFloats {
  CPPGC_STACK_ALLOCATED();

 public:
  void Add(const PositionedFloat& positioned_float,
           const InlineBreakToken* parallel_flow_break_token) {
    floats_.emplace_back(positioned_float, parallel_flow_break_token);
  }
  void SetHandledIndex(uint32_t index) { handled_index_ = index; }

  bool Empty() const { return floats_.empty(); }
  uint32_t Count() const { return static_cast<uint32_t>(floats_.size()); }
  const LeadingFloat& At(uint32_t index) const { return floats_[index]; }
  // The index of the item after the last float that was placed.
  uint32_t HandledIndex() const { return handled_index_; }

 private:
  HeapValueVector<LeadingFloat> floats_;
  uint32_t handled_index_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LEADING_FLOATS_H_
