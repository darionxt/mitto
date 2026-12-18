// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_column.h"

namespace mitto {

LayoutTableColumn::LayoutTableColumn(Node* node) : LayoutBox(node) {
  AddType(kTableCol);
}

void LayoutTableColumn::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
  LayoutBox::Trace(visitor);
}

const char* LayoutTableColumn::GetName() const {
  return IsColumnGroup() ? "LayoutTableColGroup" : "LayoutTableCol";
}

bool LayoutTableColumn::CanHaveChildren() const {
  return IsColumnGroup();
}

LayoutObjectChildList* LayoutTableColumn::VirtualChildren() {
  return &children_;
}

const LayoutObjectChildList* LayoutTableColumn::VirtualChildren() const {
  return &children_;
}

bool LayoutTableColumn::IsChildAllowed(LayoutObject* child,
                                       const ComputedStyle& style) const {
  return child->IsLayoutTableCol() && style.Display() == EDisplay::kTableColumn;
}

}  // namespace mitto
