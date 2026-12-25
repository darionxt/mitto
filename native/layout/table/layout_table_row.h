// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A row of a table. What is not a cell goes into an anonymous one.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_row.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_row.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_ROW_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_ROW_H_

#include "mitto/layout/layout_block.h"

namespace mitto {

class LayoutTable;
class LayoutTableSection;

class LayoutTableRow final : public LayoutBlock {
 public:
  explicit LayoutTableRow(Node* node);

  static LayoutTableRow* CreateAnonymousWithParent(const LayoutObject& parent);

  const char* GetName() const override;

  LayoutTableRow* NextRow() const;
  LayoutTableSection* Section() const;
  LayoutTable* Table() const;

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;
  void RemoveChild(LayoutObject* child) override;
  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;
  bool CanMergeWith(const LayoutBoxModelObject& other) const override;
  bool RespectsCSSOverflow() const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void WillBeRemovedFromTree() override;

 private:
  void AddChildBeforeDescendant(LayoutObject* new_child,
                                LayoutObject* before_descendant);
};

template <>
struct DowncastTraits<LayoutTableRow> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsTableRow();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_ROW_H_
