// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The way to a box that spans all the columns around it.
//
// Upstream: third_party/blink/renderer/core/layout/column_spanner_path.h

#ifndef MITTO_LAYOUT_COLUMN_SPANNER_PATH_H_
#define MITTO_LAYOUT_COLUMN_SPANNER_PATH_H_

#include "mitto/layout/block_node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutBox;

// A path from the multicol container and down to a column spanner, each
// container represented as a step on the path. The outermost node is the
// multicol container, and the innermost one is the spanner itself. It is
// generated during the initial layout (column balancing) pass, and then sent
// into the layout algorithms in the next pass(es), so that we can tell whether
// a node is on the path between the multicol container and the spanner.
class ColumnSpannerPath final
    : public cppgc::GarbageCollected<ColumnSpannerPath> {
 public:
  explicit ColumnSpannerPath(BlockNode block,
                             const ColumnSpannerPath* child = nullptr)
      : box_(block.GetLayoutBox()), child_(child) {}

  ColumnSpannerPath(const ColumnSpannerPath&) = delete;
  ColumnSpannerPath& operator=(const ColumnSpannerPath&) = delete;

  BlockNode GetBlockNode() const { return BlockNode(box_.Get()); }
  const ColumnSpannerPath* Child() const { return child_.Get(); }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(box_);
    visitor->Trace(child_);
  }

 private:
  const cppgc::Member<LayoutBox> box_;
  const cppgc::Member<const ColumnSpannerPath> child_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_COLUMN_SPANNER_PATH_H_
