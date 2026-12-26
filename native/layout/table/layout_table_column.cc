// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_column.h"

#include <stddef.h>

#include <optional>

#include "mitto/dom/html_table_elements.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/table_break_token_data.h"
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
  const TableColumnGeometry* const geometry =
      table->GetPhysicalFragment(0)->GetTableFragmentData()->FindColumn(*this);
  if (!geometry) {
    return PhysicalSize();
  }

  const WritingDirectionMode direction = Style().GetWritingDirection();
  LogicalSize size(geometry->inline_size,
                   TableBorderSpacing(table->Style()).block_size * -2);
  for (size_t i = 0; i < table->PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *table->GetPhysicalFragment(i);
    size.block_size +=
        fragment.GetTableFragmentData()->GridRect().size.block_size -
        (fragment.Padding() + fragment.Borders())
            .ConvertToLogical(direction)
            .BlockSum();
  }
  return ToPhysicalSize(size, table->Style().GetWritingMode());
}

PhysicalOffset LayoutTableColumn::PhysicalLocation() const {
  PhysicalOffset offset;
  ForAllSynthesizedFragments([&](const SynthesizedFragment& fragment) {
    if (DynamicTo<LayoutTableColumn>(Parent())) {
      offset = fragment.rect.offset;
    } else {
      offset =
          fragment.offset_from_root_fragmentation_context -
          Table()->GetPhysicalFragment(0)->OffsetFromRootFragmentationContext();
    }
    // Stop walking. We only need the first "fragment".
    return false;
  });
  return offset;
}

std::vector<PhysicalRect> LayoutTableColumn::PartsRelativeToFirst() const {
  std::vector<PhysicalRect> parts;
  PhysicalOffset first_offset;
  ForAllSynthesizedFragments([&](const SynthesizedFragment& fragment) {
    if (parts.empty()) {
      first_offset = fragment.offset_from_root_fragmentation_context;
    }
    parts.emplace_back(
        fragment.offset_from_root_fragmentation_context - first_offset,
        fragment.rect.size);
    return true;
  });
  return parts;
}

void LayoutTableColumn::ForAllSynthesizedFragments(
    base::FunctionRef<bool(const SynthesizedFragment&)> callback) const {
  const LayoutTable* const table = Table();
  if (!table) {
    return;
  }
  const auto* const parent_colgroup = DynamicTo<LayoutTableColumn>(Parent());
  const WritingDirectionMode writing_direction = Style().GetWritingDirection();

  for (size_t i = 0; i < table->PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& fragment = *table->GetPhysicalFragment(i);
    const TableFragmentData& table_data = *fragment.GetTableFragmentData();
    const TableColumnGeometry* const geometry = table_data.FindColumn(*this);
    if (!geometry) {
      return;
    }

    // In a copy of repeated content nothing says which fragments hold captions
    // alone. A column has a rect without a height in those, as in Chrome.
    const TableBreakTokenData* table_break_token_data = nullptr;
    const BlockBreakToken* const break_token = fragment.GetBreakToken();
    if (break_token && !break_token->IsRepeatedActualBreak()) {
      table_break_token_data =
          DynamicTo<TableBreakTokenData>(break_token->TokenData());
      if (table_break_token_data &&
          !table_break_token_data->has_entered_table_box) {
        // We haven't got to the table grid yet. No table columns here. Keep
        // looking.
        continue;
      }
    }

    const WritingModeConverter table_converter(writing_direction,
                                               fragment.Size());
    // Unite all table sections in this table fragment to calculate the
    // block-size of the table column / table column group.
    LogicalRect sections_bounding_box;
    for (const PhysicalFragmentLink& child : fragment.Children()) {
      // The tree may have changed since the layout that this reads.
      if (!child->IsLayoutObjectDestroyedOrMoved() && child->IsTableSection()) {
        sections_bounding_box.Unite(table_converter.ToLogical(
            PhysicalRect(child.offset, child->Size())));
      }
    }
    sections_bounding_box.offset.inline_offset = geometry->inline_offset;
    sections_bounding_box.size.inline_size = geometry->inline_size;
    LogicalRect logical_rect(geometry->inline_offset, LayoutUnit(),
                             geometry->inline_size, LayoutUnit());
    logical_rect.Unite(sections_bounding_box);

    PhysicalSize container_size = fragment.Size();
    PhysicalOffset additional_offset_from_table_fragment;
    if (parent_colgroup) {
      const TableColumnGeometry& group_geometry =
          *table_data.FindColumn(*parent_colgroup);
      // Make the rectangle relative to the parent table-column-group, but keep
      // track of the offset that we subtract from the "fragment" rect by doing
      // so, to make it possible to calculate the table column offset relatively
      // to the root fragmentation context.
      const LogicalOffset additional_offset(group_geometry.inline_offset,
                                            logical_rect.offset.block_offset);
      logical_rect.offset.inline_offset -= group_geometry.inline_offset;
      logical_rect.offset.block_offset = LayoutUnit();
      container_size =
          ToPhysicalSize(LogicalSize(group_geometry.inline_size,
                                     sections_bounding_box.size.block_size),
                         writing_direction.GetWritingMode());
      additional_offset_from_table_fragment =
          table_converter.ToPhysical(additional_offset, container_size);
    } else {
      // The geometry is relative to the inline-start edge of sections, so we
      // have to add inline-start border/padding and initial border-spacing
      // manually.
      logical_rect.offset.inline_offset +=
          (fragment.Padding() + fragment.Borders())
              .ConvertToLogical(writing_direction)
              .inline_start +
          TableBorderSpacing(table->Style()).inline_size;
    }

    const PhysicalRect rect =
        WritingModeConverter(writing_direction, container_size)
            .ToPhysical(logical_rect);
    if (!callback({rect, additional_offset_from_table_fragment + rect.offset +
                             fragment.OffsetFromRootFragmentationContext()})) {
      return;
    }

    if (table_break_token_data && table_break_token_data->is_past_table_box) {
      // End of table grid. Only bottom captions to follow. No table columns
      // there.
      return;
    }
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
