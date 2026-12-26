// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A table as the layout algorithms take it, with the borders and the columns
// that its box keeps.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_node.h
// Upstream: third_party/blink/renderer/core/layout/table/table_node.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_NODE_H_
#define MITTO_LAYOUT_TABLE_TABLE_NODE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/table/table_borders.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"

namespace mitto {

// Table specific extensions to BlockNode.
class TableNode final : public BlockNode {
 public:
  explicit TableNode(LayoutBox* box) : BlockNode(box) {}

  const BoxStrut& GetTableBordersStrut() const;

  // The box keeps them until its grid or a border in it changes.
  const TableBorders* GetTableBorders() const;

  scoped_refptr<const TableTypes::Columns> GetColumnConstraints(
      const TableGroupedChildren& grouped_children) const;

  LayoutUnit ComputeTableInlineSize(const ConstraintSpace& space,
                                    const BoxStrut& border_padding) const;

  LayoutUnit ComputeCaptionBlockSize(const ConstraintSpace& space) const;

  // Tables are special in that their max intrinsic-size can be "infinite"
  // (they should consume as much space as possible). However a lot of layout
  // modes (flex/grid) don't deal well with "infinite" max intrinsic-size, so
  // we disable this behaviour whenever we are an arbitrary descendant of one
  // of these layout modes.
  //
  // TODO(layout-dev): This isn't ideal, as we may have a fixed inline-size
  // parent where an "infinite" size would be fine.
  bool AllowColumnPercentages(bool is_layout_pass) const;
};

template <>
struct DowncastTraits<TableNode> {
  static bool AllowFrom(const LayoutInputNode& node) { return node.IsTable(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_NODE_H_
