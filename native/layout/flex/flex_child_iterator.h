// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The children of a flexible box in the order that `order`, or the
// -webkit-box-ordinal-group of a -webkit-box, puts them in.
//
// Upstream: third_party/blink/renderer/core/layout/flex/flex_child_iterator.h
// Upstream: third_party/blink/renderer/core/layout/flex/flex_child_iterator.cc

#ifndef MITTO_LAYOUT_FLEX_FLEX_CHILD_ITERATOR_H_
#define MITTO_LAYOUT_FLEX_FLEX_CHILD_ITERATOR_H_

#include <stdint.h>

#include "base/check_op.h"
#include "base/memory/stack_allocated.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/block_node.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FlexChildIterator {
  STACK_ALLOCATED();

 public:
  explicit FlexChildIterator(const BlockNode node);

  // Returns the next block node which should be laid out.
  BlockNode NextChild() {
    DCHECK_LE(position_, children_.size());
    if (position_ == children_.size()) {
      return nullptr;
    }
    return children_[position_++].child;
  }

  // Unsigned and of 32 bits, as Blink's, which divides sizes by it.
  uint32_t size() const { return static_cast<uint32_t>(children_.size()); }

  struct ChildWithOrder {
   public:
    // Without default member initializers, which a struct inside a class
    // cannot use before the end of that class, where HeapValueVector already
    // asks whether it has a default value.
    ChildWithOrder() : child(nullptr), order(0) {}
    ChildWithOrder(BlockNode child, int order) : child(child), order(order) {}

    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(child); }

    BlockNode child;
    int order;
  };

 private:
  // |children_| cannot be modified except in ctor;
  HeapValueVector<ChildWithOrder> children_;
  size_t position_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_FLEX_CHILD_ITERATOR_H_
