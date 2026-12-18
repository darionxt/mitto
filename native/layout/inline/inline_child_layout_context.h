// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the lines of a block share while the block is laid out.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_child_layout_context.h

#ifndef MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_
#define MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_

#include "mitto/layout/inline/inline_node.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class BoxFragmentBuilder;

// The block makes one, and gives it to InlineNode::Layout() for every line. No
// line keeps anything in it yet.
class InlineChildLayoutContext {
  CPPGC_STACK_ALLOCATED();

 public:
  InlineChildLayoutContext(const InlineNode& node,
                           BoxFragmentBuilder* container_builder) {}
  InlineChildLayoutContext(const InlineChildLayoutContext&) = delete;
  InlineChildLayoutContext& operator=(const InlineChildLayoutContext&) = delete;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_
