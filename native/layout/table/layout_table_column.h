// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A column of a table, or a group of them, which may hold columns alone. It has
// no content: it gives its columns a width, a border and a background.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_column.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_column.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_COLUMN_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_COLUMN_H_

#include <stddef.h>
#include <stdint.h>

#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object_child_list.h"

namespace mitto {

class LayoutTable;

class LayoutTableColumn final : public LayoutBox {
 public:
  explicit LayoutTableColumn(Node* node);

  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;
  bool IsColumnGroup() const {
    return Style().Display() == EDisplay::kTableColumnGroup;
  }

  LayoutTable* Table() const;

  // The columns that it stands for, from 1 to 1000, by its own attribute alone.
  size_t Span() const { return span_; }
  // Called as an attribute of the element changes it.
  void UpdateSpanFromElement();

  // The columns in it, which have no layout of their own, need none now.
  void ClearNeedsLayoutForChildren() const;

  bool CanHaveChildren() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void InsertedIntoTree() override;
  void WillBeRemovedFromTree() override;

 private:
  LayoutObjectChildList* VirtualChildren() override;
  const LayoutObjectChildList* VirtualChildren() const override;

  uint32_t span_ = 1;
  LayoutObjectChildList children_;
};

template <>
struct DowncastTraits<LayoutTableColumn> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutTableCol();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_COLUMN_H_
