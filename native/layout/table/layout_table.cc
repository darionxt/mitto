// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/table/layout_table_section.h"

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

void LayoutTable::AddChild(LayoutObject* new_child,
                           LayoutObject* before_child) {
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

}  // namespace mitto
