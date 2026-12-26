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

#include <stddef.h>

#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/layout_block_flow.h"

namespace mitto {

class LayoutTable;

class LayoutTableCell final : public LayoutBlockFlow {
 public:
  explicit LayoutTableCell(Node* node);

  static LayoutTableCell* CreateAnonymousWithParent(const LayoutObject& parent);

  const char* GetName() const override;

  LayoutTable* Table() const;

  // The columns that it spans, from 1 to 1000.
  size_t ColSpan() const;
  // The rows that it spans, which may overflow the section. Those of a rowspan
  // of 0, which stands for all rows, are the most that a cell can have.
  size_t ComputedRowSpan() const;
  // Called as an attribute of the element changes either.
  void ColSpanOrRowSpanChanged();

  // The borders that the cell had as it computed the min-content and
  // max-content size that it keeps. Collapsed ones change with other parts of
  // the table.
  const BoxStrut& IntrinsicLogicalWidthsBorderSizes() const {
    return intrinsic_logical_widths_border_sizes_;
  }
  void SetIntrinsicLogicalWidthsBorderSizes(const BoxStrut& border_sizes) {
    intrinsic_logical_widths_border_sizes_ = border_sizes;
  }

  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;
  bool CreatesNewFormattingContext() const override;
  bool CanMergeWith(const LayoutBoxModelObject& other) const override;
  PhysicalBoxStrut BorderOutsets() const override;

  // A cell that was measured anew may be of another size than its row and its
  // section found, so neither uses the result that it keeps.
  void InvalidateLayoutResultCacheAfterMeasure() const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void WillBeRemovedFromTree() override;

 private:
  void UpdateColAndRowSpanFlags();

  BoxStrut intrinsic_logical_widths_border_sizes_;

  // Colspan or rowspan are rare, so we keep the values in DOM.
  bool has_col_span_ : 1 = false;
  bool has_rowspan_ : 1 = false;
};

template <>
struct DowncastTraits<LayoutTableCell> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsTableCell();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CELL_H_
