// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A cell of a table, which is a block container.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_cell.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_cell.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CELL_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CELL_H_

#include "mitto/layout/layout_block_flow.h"

namespace mitto {

class LayoutTableCell final : public LayoutBlockFlow {
 public:
  explicit LayoutTableCell(Node* node);

  static LayoutTableCell* CreateAnonymousWithParent(const LayoutObject& parent);

  const char* GetName() const override;

  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;
  bool CanMergeWith(const LayoutBoxModelObject& other) const override;

 private:
};

template <>
struct DowncastTraits<LayoutTableCell> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsTableCell();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CELL_H_
