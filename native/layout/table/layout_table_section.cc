// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_section.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/layout_table_row.h"

namespace mitto {

namespace {

bool CanBeDirectChild(const LayoutObject* new_child) {
  return new_child->IsTableRow();
}

}  // namespace

LayoutTableSection::LayoutTableSection(Node* node) : LayoutBlock(node) {
  AddType(kTableSection);
}

// static
LayoutTableSection* LayoutTableSection::CreateAnonymousWithParent(
    const LayoutObject& parent) {
  auto* const section =
      bindings::MakeGarbageCollected<LayoutTableSection>(nullptr);
  section->SetDocumentForAnonymous(parent.GetDocument());
  section->SetStyle(
      CreateAnonymousStyle(parent.Style(), EDisplay::kTableRowGroup));
  return section;
}

bool LayoutTableSection::IsEmpty() const {
  return !FirstChild();
}

LayoutTable* LayoutTableSection::Table() const {
  return To<LayoutTable>(Parent());
}

uint32_t LayoutTableSection::NumRows() const {
  uint32_t num_rows = 0;
  for (const LayoutObject* row = FirstChild(); row; row = row->NextSibling()) {
    ++num_rows;
  }
  return num_rows;
}

void LayoutTableSection::AddChild(LayoutObject* new_child,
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
  LayoutTableRow* const row = LayoutTableRow::CreateAnonymousWithParent(*this);
  LayoutBox::AddChild(row, before_child);
  row->AddChild(new_child);
}

void LayoutTableSection::RemoveChild(LayoutObject* child) {
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
  LayoutBlock::RemoveChild(child);
}

void LayoutTableSection::WillBeRemovedFromTree() {
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
  LayoutBlock::WillBeRemovedFromTree();
}

void LayoutTableSection::StyleDidChange(const ComputedStyle* old_style,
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

bool LayoutTableSection::RespectsCSSOverflow() const {
  return false;
}

void LayoutTableSection::AddChildBeforeDescendant(
    LayoutObject* new_child,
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
  CHECK(container->IsTableRow());
  container->AddChild(new_child, before_descendant);
}

LayoutBox* LayoutTableSection::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  return CreateAnonymousWithParent(*parent);
}

const char* LayoutTableSection::GetName() const {
  return "LayoutTableSection";
}

bool LayoutTableSection::CanMergeWith(const LayoutBoxModelObject& other) const {
  return other.IsTableSection();
}

}  // namespace mitto
