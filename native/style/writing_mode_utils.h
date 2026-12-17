// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Four values, one for each side of a box, taken by the sides that the box
// names and read by the sides that its writing mode names, or the other way
// around.
//
// Upstream: third_party/blink/renderer/platform/text/writing_mode_utils.h

#ifndef MITTO_STYLE_WRITING_MODE_UTILS_H_
#define MITTO_STYLE_WRITING_MODE_UTILS_H_

#include "base/memory/stack_allocated.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

// PhysicalToLogical, LogicalToPhysical and LogicalToLogical take four values
// and give each by its side in the other orientation. All four are evaluated,
// so they suit values that are at hand. PhysicalToLogicalGetter takes four
// getters instead and calls the one of the side that it is asked for.

template <typename Value>
class PhysicalToLogical {
  STACK_ALLOCATED();

 public:
  PhysicalToLogical(WritingDirectionMode writing_direction,
                    Value top,
                    Value right,
                    Value bottom,
                    Value left)
      : writing_direction_(writing_direction),
        top_(top),
        right_(right),
        bottom_(bottom),
        left_(left) {}

  Value InlineStart() const {
    if (writing_direction_.IsHorizontal())
      return writing_direction_.IsLtr() ? left_ : right_;
    return ValueFor(writing_direction_.InlineStart());
  }

  Value InlineEnd() const {
    if (writing_direction_.IsHorizontal())
      return writing_direction_.IsLtr() ? right_ : left_;
    return ValueFor(writing_direction_.InlineEnd());
  }

  Value BlockStart() const {
    if (writing_direction_.IsHorizontal())
      return top_;
    return ValueFor(writing_direction_.BlockStart());
  }

  Value BlockEnd() const {
    if (writing_direction_.IsHorizontal())
      return bottom_;
    return ValueFor(writing_direction_.BlockEnd());
  }

  Value LineOver() const {
    return writing_direction_.IsHorizontal()
               ? top_
               : ValueFor(writing_direction_.LineOver());
  }

  Value LineUnder() const {
    return writing_direction_.IsHorizontal()
               ? bottom_
               : ValueFor(writing_direction_.LineUnder());
  }

 private:
  Value ValueFor(PhysicalDirection direction) const {
    switch (direction) {
      case PhysicalDirection::kUp:
        return top_;
      case PhysicalDirection::kRight:
        return right_;
      case PhysicalDirection::kDown:
        return bottom_;
      case PhysicalDirection::kLeft:
        return left_;
    }
    return top_;
  }

  WritingDirectionMode writing_direction_;
  Value top_;
  Value right_;
  Value bottom_;
  Value left_;
};

template <typename Value>
class LogicalToPhysical {
  STACK_ALLOCATED();

 public:
  LogicalToPhysical(WritingDirectionMode writing_direction,
                    Value inline_start,
                    Value inline_end,
                    Value block_start,
                    Value block_end)
      : writing_direction_(writing_direction),
        inline_start_(inline_start),
        inline_end_(inline_end),
        block_start_(block_start),
        block_end_(block_end) {}

  Value Left() const {
    if (writing_direction_.IsHorizontal())
      return writing_direction_.IsLtr() ? inline_start_ : inline_end_;
    return writing_direction_.IsFlippedBlocks() ? block_end_ : block_start_;
  }

  Value Right() const {
    if (writing_direction_.IsHorizontal())
      return writing_direction_.IsLtr() ? inline_end_ : inline_start_;
    return writing_direction_.IsFlippedBlocks() ? block_start_ : block_end_;
  }

  Value Top() const {
    if (writing_direction_.IsHorizontal())
      return block_start_;
    if (writing_direction_.GetWritingMode() == WritingMode::kSidewaysLr) {
      return writing_direction_.IsLtr() ? inline_end_ : inline_start_;
    }
    return writing_direction_.IsLtr() ? inline_start_ : inline_end_;
  }

  Value Bottom() const {
    if (writing_direction_.IsHorizontal())
      return block_end_;
    if (writing_direction_.GetWritingMode() == WritingMode::kSidewaysLr) {
      return writing_direction_.IsLtr() ? inline_start_ : inline_end_;
    }
    return writing_direction_.IsLtr() ? inline_end_ : inline_start_;
  }

 private:
  WritingDirectionMode writing_direction_;
  Value inline_start_;  // a.k.a. start
  Value inline_end_;    // a.k.a. end
  Value block_start_;   // a.k.a. before
  Value block_end_;     // a.k.a. after
};

template <typename Value>
class LogicalToLogical {
  STACK_ALLOCATED();

 public:
  LogicalToLogical(WritingDirectionMode from_writing_direction,
                   WritingDirectionMode to_writing_direction,
                   Value inline_start,
                   Value inline_end,
                   Value block_start,
                   Value block_end)
      : LogicalToLogical(to_writing_direction,
                         LogicalToPhysical<Value>(from_writing_direction,
                                                  inline_start,
                                                  inline_end,
                                                  block_start,
                                                  block_end)) {}

  Value InlineStart() const { return logical_.InlineStart(); }
  Value BlockStart() const { return logical_.BlockStart(); }
  Value InlineEnd() const { return logical_.InlineEnd(); }
  Value BlockEnd() const { return logical_.BlockEnd(); }

 private:
  LogicalToLogical(WritingDirectionMode to_writing_direction,
                   LogicalToPhysical<Value> physical)
      : logical_(to_writing_direction,
                 physical.Top(),
                 physical.Right(),
                 physical.Bottom(),
                 physical.Left()) {}

  PhysicalToLogical<Value> logical_;
};

template <typename Value, typename Object>
class PhysicalToLogicalGetter {
  STACK_ALLOCATED();

 public:
  using Getter = Value (Object::*)() const;
  PhysicalToLogicalGetter(WritingDirectionMode writing_direction,
                          const Object& object,
                          Getter top_getter,
                          Getter right_getter,
                          Getter bottom_getter,
                          Getter left_getter)
      : object_(object),
        converter_(writing_direction,
                   top_getter,
                   right_getter,
                   bottom_getter,
                   left_getter) {}

  Value InlineStart() const { return (object_.*converter_.InlineStart())(); }
  Value InlineEnd() const { return (object_.*converter_.InlineEnd())(); }
  Value BlockStart() const { return (object_.*converter_.BlockStart())(); }
  Value BlockEnd() const { return (object_.*converter_.BlockEnd())(); }

 private:
  const Object& object_;
  PhysicalToLogical<Getter> converter_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_WRITING_MODE_UTILS_H_
