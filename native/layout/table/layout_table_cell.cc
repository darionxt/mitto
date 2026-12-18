// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_cell.h"

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

LayoutTableCell::LayoutTableCell(Node* node) : LayoutBlockFlow(node) {
  AddType(kTableCell);
}

// static
LayoutTableCell* LayoutTableCell::CreateAnonymousWithParent(
    const LayoutObject& parent) {
  auto* const cell = bindings::MakeGarbageCollected<LayoutTableCell>(nullptr);
  cell->SetDocumentForAnonymous(parent.GetDocument());
  cell->SetStyle(CreateAnonymousStyle(parent.Style(), EDisplay::kTableCell));
  return cell;
}

LayoutBox* LayoutTableCell::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  return CreateAnonymousWithParent(*parent);
}

const char* LayoutTableCell::GetName() const {
  return "LayoutTableCell";
}

bool LayoutTableCell::CanMergeWith(const LayoutBoxModelObject& other) const {
  return other.IsTableCell();
}

}  // namespace mitto
