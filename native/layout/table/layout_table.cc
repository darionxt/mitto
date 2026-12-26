// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table.h"

#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/layout_table_section.h"
#include "mitto/layout/table/table_borders.h"

namespace mitto {

namespace {

bool CanBeDirectChild(const LayoutObject* new_child) {
  return new_child->IsTableCaption() || new_child->IsLayoutTableCol() ||
         new_child->IsTableSection();
}

}  // namespace

LayoutTable::LayoutTable(Node* node) : LayoutBlock(node) {
  AddType(kTable);
}

LayoutTable::~LayoutTable() = default;

// static
LayoutTable* LayoutTable::CreateAnonymousWithParent(
    const LayoutObject& parent) {
  auto* const table = bindings::MakeGarbageCollected<LayoutTable>(nullptr);
  table->SetDocumentForAnonymous(parent.GetDocument());
  table->SetStyle(CreateAnonymousStyle(
      parent.Style(),
      parent.IsLayoutInline() ? EDisplay::kInlineTable : EDisplay::kTable));
  return table;
}

void LayoutTable::SetCachedTableBorders(
    scoped_refptr<const TableBorders> table_borders) {
  cached_table_borders_ = std::move(table_borders);
}

scoped_refptr<const TableTypes::Columns>
LayoutTable::GetCachedTableColumnConstraints() {
  if (IsTableColumnConstraintsDirty()) {
    cached_table_columns_.reset();
  }
  return cached_table_columns_;
}

void LayoutTable::SetCachedTableColumnConstraints(
    scoped_refptr<const TableTypes::Columns> columns) {
  cached_table_columns_ = std::move(columns);
  SetTableColumnConstraintsDirty(false);
}

void LayoutTable::GridBordersChanged() {
  cached_table_borders_.reset();
  if (HasCollapsedBorders()) {
    // If borders change, table fragment must be regenerated.
    SetNeedsLayoutAndIntrinsicWidthsRecalc();
  }
}

void LayoutTable::TableGridStructureChanged() {
  cached_table_borders_.reset();
}

void LayoutTable::AddChild(LayoutObject* new_child,
                           LayoutObject* before_child) {
  TableGridStructureChanged();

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
  LayoutTableSection* const section =
      LayoutTableSection::CreateAnonymousWithParent(*this);
  LayoutBox::AddChild(section, before_child);
  section->AddChild(new_child);
}

void LayoutTable::RemoveChild(LayoutObject* child) {
  TableGridStructureChanged();
  LayoutBlock::RemoveChild(child);
}

void LayoutTable::StyleDidChange(const ComputedStyle* old_style,
                                 const ComputedStyle& new_style) {
  // Any change of table-layout or border-spacing asks for layout by itself.
  if (old_style &&
      (!old_style->BorderVisuallyEqual(new_style) ||
       old_style->GetWritingDirection() != new_style.GetWritingDirection() ||
       old_style->IsFixedTableLayout() != new_style.IsFixedTableLayout() ||
       old_style->EmptyCells() != new_style.EmptyCells() ||
       old_style->BorderCollapse() != new_style.BorderCollapse())) {
    GridBordersChanged();
  }
  LayoutBlock::StyleDidChange(old_style, new_style);
}

void LayoutTable::AddChildBeforeDescendant(LayoutObject* new_child,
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
  CHECK(container->IsTableSection());
  container->AddChild(new_child, before_descendant);
}

LayoutBox* LayoutTable::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  return CreateAnonymousWithParent(*parent);
}

const char* LayoutTable::GetName() const {
  return "LayoutTable";
}

bool LayoutTable::CanMergeWith(const LayoutBoxModelObject& other) const {
  return other.IsTable();
}

bool LayoutTable::IsFirstCell(const LayoutTableCell& cell) const {
  const LayoutObject* const row = cell.Parent();
  if (cell.PreviousSibling() || row->PreviousSibling()) {
    return false;
  }
  const TableGroupedChildren grouped_children(
      BlockNode(const_cast<LayoutTable*>(this)));
  const TableGroupedChildrenIterator first_section = grouped_children.begin();
  return first_section != grouped_children.end() &&
         (*first_section).GetLayoutBox() == row->Parent();
}

PhysicalBoxStrut LayoutTable::BorderOutsets() const {
  if (HasCollapsedBorders() && cached_table_borders_) {
    return cached_table_borders_->TableBorder().ConvertToPhysical(
        Style().GetWritingDirection());
  }
  return LayoutBlock::BorderOutsets();
}

}  // namespace mitto
