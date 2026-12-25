// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_column.h"

#include <optional>

#include "mitto/dom/html_table_elements.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"

namespace mitto {

LayoutTableColumn::LayoutTableColumn(Node* node) : LayoutBox(node) {
  AddType(kTableCol);
  UpdateSpanFromElement();
}

void LayoutTableColumn::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
  LayoutBox::Trace(visitor);
}

const char* LayoutTableColumn::GetName() const {
  return IsColumnGroup() ? "LayoutTableColGroup" : "LayoutTableCol";
}

LayoutTable* LayoutTableColumn::Table() const {
  const LayoutObject* const parent = Parent();
  if (!parent) {
    return nullptr;
  }
  // The parent of a column may be its group.
  return To<LayoutTable>(parent->IsTable() ? Parent() : parent->Parent());
}

void LayoutTableColumn::UpdateSpanFromElement() {
  const Element* const element = GetElement();
  const bool is_column_element =
      element &&
      (element->HasHTMLTagName(u"col") || element->HasHTMLTagName(u"colgroup"));
  const uint32_t old_span = span_;
  span_ = is_column_element
              ? static_cast<const HTMLTableColElement*>(element)->Span()
              : 1;
  if (span_ == old_span) {
    return;
  }
  if (LayoutTable* const table = Table()) {
    SetNeedsLayoutAndIntrinsicWidthsRecalc();
    table->GridBordersChanged();
  }
}

void LayoutTableColumn::ClearNeedsLayoutForChildren() const {
  for (LayoutObject* child = children_.FirstChild(); child;
       child = child->NextSibling()) {
    child->ClearNeedsLayout();
  }
}

void LayoutTableColumn::StyleDidChange(const ComputedStyle* old_style,
                                       const ComputedStyle& new_style) {
  LayoutTable* const table = Table();
  if (table && old_style) {
    const bool is_table_fixed = table->Style().IsFixedTableLayout();
    if (!old_style->BorderVisuallyEqual(new_style) ||
        TableTypes::CreateColumn(*old_style,
                                 /*default_inline_size=*/std::nullopt,
                                 is_table_fixed) !=
            TableTypes::CreateColumn(new_style,
                                     /*default_inline_size=*/std::nullopt,
                                     is_table_fixed)) {
      table->GridBordersChanged();
    }
  }
  LayoutBox::StyleDidChange(old_style, new_style);
  if (table && SelfNeedsFullLayout()) {
    table->SetIntrinsicLogicalWidthsDirty();
  }
}

void LayoutTableColumn::InsertedIntoTree() {
  LayoutBox::InsertedIntoTree();
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
}

void LayoutTableColumn::WillBeRemovedFromTree() {
  LayoutBox::WillBeRemovedFromTree();
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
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
