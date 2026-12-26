// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_column.h"

#include <optional>

#include "mitto/dom/html_table_elements.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/table_fragment_data.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"
#include "mitto/layout/table/table_layout_utils.h"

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

PhysicalSize LayoutTableColumn::StitchedSize() const {
  const LayoutTable* const table = Table();
  if (!table || !table->PhysicalFragmentCount()) {
    return PhysicalSize();
  }
  const PhysicalBoxFragment& fragment = *table->GetPhysicalFragment(0);
  const TableColumnGeometry* const geometry =
      fragment.GetTableFragmentData()->FindColumn(*this);
  if (!geometry) {
    return PhysicalSize();
  }
  const WritingDirectionMode direction = Style().GetWritingDirection();
  return ToPhysicalSize(
      LogicalSize(geometry->inline_size,
                  fragment.GetTableFragmentData()->GridRect().size.block_size -
                      TableBorderSpacing(table->Style()).block_size * 2 -
                      (fragment.Padding() + fragment.Borders())
                          .ConvertToLogical(direction)
                          .BlockSum()),
      table->Style().GetWritingMode());
}

PhysicalOffset LayoutTableColumn::PhysicalLocation() const {
  const std::optional<PhysicalRect> rect = RectInParent();
  return rect ? rect->offset : PhysicalOffset();
}

PhysicalSize LayoutTableColumn::SizeAlongSections() const {
  const std::optional<PhysicalRect> rect = RectInParent();
  return rect ? rect->size : PhysicalSize();
}

std::optional<PhysicalRect> LayoutTableColumn::RectInParent() const {
  const LayoutTable* const table = Table();
  if (!table || !table->PhysicalFragmentCount()) {
    return std::nullopt;
  }
  const PhysicalBoxFragment& fragment = *table->GetPhysicalFragment(0);
  const TableFragmentData& table_data = *fragment.GetTableFragmentData();
  const TableColumnGeometry* const geometry = table_data.FindColumn(*this);
  if (!geometry) {
    return std::nullopt;
  }

  // Unite all table sections in this table fragment to calculate the
  // block-size of the table column / table column group.
  const WritingDirectionMode writing_direction = Style().GetWritingDirection();
  const WritingModeConverter table_converter(writing_direction,
                                             fragment.Size());
  LogicalRect sections_bounding_box;
  for (const PhysicalFragmentLink& child : fragment.Children()) {
    // The tree may have changed since the layout that this reads.
    if (!child->IsLayoutObjectDestroyedOrMoved() && child->IsTableSection()) {
      sections_bounding_box.Unite(
          table_converter.ToLogical(PhysicalRect(child.offset, child->Size())));
    }
  }
  sections_bounding_box.offset.inline_offset = geometry->inline_offset;
  sections_bounding_box.size.inline_size = geometry->inline_size;
  LogicalRect logical_rect(geometry->inline_offset, LayoutUnit(),
                           geometry->inline_size, LayoutUnit());
  logical_rect.Unite(sections_bounding_box);

  PhysicalSize container_size = fragment.Size();
  if (const auto* const group = DynamicTo<LayoutTableColumn>(Parent())) {
    // Make the rectangle relative to the parent table-column-group.
    const TableColumnGeometry& group_geometry = *table_data.FindColumn(*group);
    logical_rect.offset.inline_offset -= group_geometry.inline_offset;
    logical_rect.offset.block_offset = LayoutUnit();
    container_size =
        ToPhysicalSize(LogicalSize(group_geometry.inline_size,
                                   sections_bounding_box.size.block_size),
                       writing_direction.GetWritingMode());
  } else {
    // The geometry is relative to the inline-start edge of sections, so we have
    // to add inline-start border/padding and initial border-spacing manually.
    logical_rect.offset.inline_offset +=
        (fragment.Padding() + fragment.Borders())
            .ConvertToLogical(writing_direction)
            .inline_start +
        TableBorderSpacing(table->Style()).inline_size;
  }
  return WritingModeConverter(writing_direction, container_size)
      .ToPhysical(logical_rect);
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
