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

#include <vector>

#include "base/functional/function_ref.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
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

  // Where its geometry is among those of the table. The layout of the table
  // sets it, so it is out of date for one that the table has no column for any
  // more.
  size_t ColumnIndex() const { return column_index_; }
  void SetColumnIndex(size_t column_index) { column_index_ = column_index; }

  // The columns in it, which have no layout of their own, need none now.
  void ClearNeedsLayoutForChildren() const;

  // It has no fragment, so these say where the fragment of the table has its
  // cells. All are zero where the table has no column for it.
  PhysicalSize StitchedSize() const override;
  PhysicalOffset PhysicalLocation() const override;
  // Its part in each fragment of the table that has sections, from the start of
  // the first of those to the end of the last one, which StitchedSize() does
  // not go by. Relative to the first part.
  std::vector<PhysicalRect> PartsRelativeToFirst() const;

  bool CanHaveChildren() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void InsertedIntoTree() override;
  void WillBeRemovedFromTree() override;

 private:
  // The part of the column in a fragment of the table.
  struct SynthesizedFragment {
    // In the part of the group that it is in, or in the fragment of the table.
    PhysicalRect rect;
    PhysicalOffset offset_from_root_fragmentation_context;
  };

  // Calls `callback` for each part, until it returns false.
  void ForAllSynthesizedFragments(
      base::FunctionRef<bool(const SynthesizedFragment&)> callback) const;

  LayoutObjectChildList* VirtualChildren() override;
  const LayoutObjectChildList* VirtualChildren() const override;

  uint32_t span_ = 1;
  size_t column_index_ = 0;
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
