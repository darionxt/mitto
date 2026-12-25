// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_row.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/layout_table_section.h"

namespace mitto {

namespace {

bool CanBeDirectChild(const LayoutObject* new_child) {
  return new_child->IsTableCell();
}

}  // namespace

LayoutTableRow::LayoutTableRow(Node* node) : LayoutBlock(node) {
  AddType(kTableRow);
}

// static
LayoutTableRow* LayoutTableRow::CreateAnonymousWithParent(
    const LayoutObject& parent) {
  auto* const row = bindings::MakeGarbageCollected<LayoutTableRow>(nullptr);
  row->SetDocumentForAnonymous(parent.GetDocument());
  row->SetStyle(CreateAnonymousStyle(parent.Style(), EDisplay::kTableRow));
  return row;
}

LayoutTableRow* LayoutTableRow::NextRow() const {
  return To<LayoutTableRow>(NextSibling());
}

LayoutTableSection* LayoutTableRow::Section() const {
  return To<LayoutTableSection>(Parent());
}

LayoutTable* LayoutTableRow::Table() const {
  const LayoutObject* const section = Parent();
  return section ? To<LayoutTable>(section->Parent()) : nullptr;
}

void LayoutTableRow::AddChild(LayoutObject* new_child,
                              LayoutObject* before_child) {
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }

  if (before_child && before_child->Parent() != this) {
    AddChildBeforeDescendant(new_child, before_child);
    return;
  }
  if (CanBeDirectChild(new_child)) {
    LayoutBox::AddChild(new_child, before_child);
    return;
  }

  LayoutObject* const after_child =
      before_child ? before_child->PreviousSibling() : LastChild();
  if (after_child && after_child->IsAnonymous()) {
    after_child->AddChild(new_child);
    return;
  }
  LayoutTableCell* const cell =
      LayoutTableCell::CreateAnonymousWithParent(*this);
  LayoutBox::AddChild(cell, before_child);
  cell->AddChild(new_child);
}

void LayoutTableRow::RemoveChild(LayoutObject* child) {
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
  LayoutBlock::RemoveChild(child);
}

void LayoutTableRow::WillBeRemovedFromTree() {
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
  LayoutBlock::WillBeRemovedFromTree();
}

void LayoutTableRow::StyleDidChange(const ComputedStyle* old_style,
                                    const ComputedStyle& new_style) {
  if (LayoutTable* const table = Table()) {
    if (old_style &&
        (!old_style->BorderVisuallyEqual(new_style) ||
         old_style->GetWritingDirection() != new_style.GetWritingDirection())) {
      table->GridBordersChanged();
    }
  }
  LayoutBlock::StyleDidChange(old_style, new_style);
}

bool LayoutTableRow::RespectsCSSOverflow() const {
  return false;
}

void LayoutTableRow::AddChildBeforeDescendant(LayoutObject* new_child,
                                              LayoutObject* before_descendant) {
  DCHECK_NE(before_descendant->Parent(), this);
  if (CanBeDirectChild(new_child)) {
    AddChild(new_child, SplitAnonymousBoxesAroundChild(before_descendant));
    return;
  }

  LayoutObject* container = before_descendant->Parent();
  while (container->Parent() != this) {
    container = container->Parent();
  }
  // Going on with a box that is not anonymous would put the child into some
  // other element's.
  CHECK(container->IsAnonymous());
  CHECK(container->IsTableCell());
  container->AddChild(new_child, before_descendant);
}

LayoutBox* LayoutTableRow::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  return CreateAnonymousWithParent(*parent);
}

const char* LayoutTableRow::GetName() const {
  return "LayoutTableRow";
}

bool LayoutTableRow::CanMergeWith(const LayoutBoxModelObject& other) const {
  return other.IsTableRow();
}

}  // namespace mitto
