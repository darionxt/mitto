// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A place where layout may go back to, to break there instead.
//
// Upstream: third_party/blink/renderer/core/layout/early_break.h

#ifndef MITTO_LAYOUT_EARLY_BREAK_H_
#define MITTO_LAYOUT_EARLY_BREAK_H_

#include "base/check_op.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/break_appeal.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutBox;

// Possible early unforced breakpoint. This represents a possible (and good)
// location to break. In cases where we run out of space at an unideal location,
// we may want to go back and break here instead.
class EarlyBreak final : public cppgc::GarbageCollected<EarlyBreak> {
 public:
  enum BreakType {
    kLine,  // Break before a specified line number.
    kBlock  // Break before or inside a specified child block.
  };

  EarlyBreak(BlockNode block,
             BreakAppeal break_appeal,
             const EarlyBreak* break_inside_child = nullptr)
      : box_(block.GetLayoutBox()),
        break_inside_child_(break_inside_child),
        type_(kBlock),
        break_appeal_(break_appeal) {}
  EarlyBreak(int line_number, BreakAppeal break_appeal)
      : line_number_(line_number), type_(kLine), break_appeal_(break_appeal) {}

  EarlyBreak(const EarlyBreak&) = delete;
  EarlyBreak& operator=(const EarlyBreak&) = delete;

  BreakType Type() const { return type_; }
  bool IsBreakBefore() const { return !break_inside_child_; }
  BlockNode GetBlockNode() const {
    CHECK_EQ(type_, kBlock);
    return BlockNode(box_.Get());
  }
  int LineNumber() const {
    DCHECK_EQ(type_, kLine);
    return line_number_;
  }
  const EarlyBreak* BreakInside() const { return break_inside_child_.Get(); }

  BreakAppeal GetBreakAppeal() const { return break_appeal_; }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(box_);
    visitor->Trace(break_inside_child_);
  }

 private:
  const cppgc::Member<LayoutBox> box_;  // Set if `type_` is kBlock.
  const cppgc::Member<const EarlyBreak> break_inside_child_;
  const int line_number_ = 0;  // Set if `type_` is kLine.
  const BreakType type_;
  const BreakAppeal break_appeal_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_EARLY_BREAK_H_
