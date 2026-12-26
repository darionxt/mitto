// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A table: its captions, columns and sections. Anything else goes into an
// anonymous section. It keeps its collapsed borders and what its columns ask
// for until something in its grid changes them.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"

namespace mitto {

class LayoutTableCell;
class TableBorders;

class LayoutTable final : public LayoutBlock {
 public:
  explicit LayoutTable(Node* node);
  ~LayoutTable() override;

  // In an inline box it is an inline table.
  static LayoutTable* CreateAnonymousWithParent(const LayoutObject& parent);

  const char* GetName() const override;

  bool HasCollapsedBorders() const {
    return Style().BorderCollapse() == EBorderCollapse::kCollapse;
  }

  // Null once something has changed them.
  const TableBorders* GetCachedTableBorders() const {
    return cached_table_borders_.get();
  }
  void SetCachedTableBorders(scoped_refptr<const TableBorders> table_borders);

  // Null too once the table needs layout again.
  scoped_refptr<const TableTypes::Columns> GetCachedTableColumnConstraints();
  void SetCachedTableColumnConstraints(
      scoped_refptr<const TableTypes::Columns> columns);

  // Any borders in table grid have changed.
  void GridBordersChanged();

  // Table descendants have been added/removed, and number of rows/columns
  // might have changed. Callers must ensure table layout gets invalidated.
  void TableGridStructureChanged();

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;
  void RemoveChild(LayoutObject* child) override;
  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;
  bool CanMergeWith(const LayoutBoxModelObject& other) const override;
  PhysicalBoxStrut BorderOutsets() const override;

  // Whether `cell`, one of this table's, is the first cell of the first row of
  // the section that shows first.
  bool IsFirstCell(const LayoutTableCell& cell) const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  void AddChildBeforeDescendant(LayoutObject* new_child,
                                LayoutObject* before_descendant);

  // Table borders are cached because computing collapsed borders is expensive.
  scoped_refptr<const TableBorders> cached_table_borders_;

  // Table columns do not depend on any outside data (e.g. ConstraintSpace).
  // They are cached because computing them is expensive.
  scoped_refptr<const TableTypes::Columns> cached_table_columns_;
};

template <>
struct DowncastTraits<LayoutTable> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsTable(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_H_
