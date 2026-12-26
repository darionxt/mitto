// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_cell.h"

#include <stdint.h>

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_table_elements.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/table/layout_table.h"

namespace mitto {

namespace {

constexpr uint32_t kDefaultSpan = 1;
constexpr uint32_t kMinColSpan = 1;
constexpr uint32_t kMaxColSpan = 1000;
constexpr uint32_t kMaxRowSpan = 65534;

// Null for a cell that is not a td or th, whose attributes say nothing.
const HTMLTableCellElement* CellElement(const LayoutTableCell& cell) {
  const Element* const element = cell.GetElement();
  return element && (element->HasHTMLTagName(u"td") ||
                     element->HasHTMLTagName(u"th"))
             ? static_cast<const HTMLTableCellElement*>(element)
             : nullptr;
}

uint32_t ParseColSpanFromDOM(const LayoutTableCell& cell) {
  const HTMLTableCellElement* const element = CellElement(cell);
  const uint32_t span = element ? element->ColSpan() : kDefaultSpan;
  DCHECK_GE(span, kMinColSpan);
  DCHECK_LE(span, kMaxColSpan);
  return span;
}

uint32_t ParseRowSpanFromDOM(const LayoutTableCell& cell) {
  const HTMLTableCellElement* const element = CellElement(cell);
  const uint32_t span = element ? element->RowSpan() : kDefaultSpan;
  DCHECK_LE(span, kMaxRowSpan);
  return span;
}

}  // namespace

LayoutTableCell::LayoutTableCell(Node* node) : LayoutBlockFlow(node) {
  AddType(kTableCell);
  UpdateColAndRowSpanFlags();
}

// static
LayoutTableCell* LayoutTableCell::CreateAnonymousWithParent(
    const LayoutObject& parent) {
  auto* const cell = bindings::MakeGarbageCollected<LayoutTableCell>(nullptr);
  cell->SetDocumentForAnonymous(parent.GetDocument());
  cell->SetStyle(CreateAnonymousStyle(parent.Style(), EDisplay::kTableCell));
  return cell;
}

LayoutTable* LayoutTableCell::Table() const {
  if (const LayoutObject* const row = Parent()) {
    if (const LayoutObject* const section = row->Parent()) {
      return To<LayoutTable>(section->Parent());
    }
  }
  return nullptr;
}

size_t LayoutTableCell::ColSpan() const {
  return has_col_span_ ? ParseColSpanFromDOM(*this) : kDefaultSpan;
}

size_t LayoutTableCell::ComputedRowSpan() const {
  if (!has_rowspan_) {
    return kDefaultSpan;
  }
  const uint32_t span = ParseRowSpanFromDOM(*this);
  return span == 0 ? kMaxRowSpan : span;
}

void LayoutTableCell::ColSpanOrRowSpanChanged() {
  UpdateColAndRowSpanFlags();
  if (LayoutTable* const table = Table()) {
    table->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    table->TableGridStructureChanged();
  }
}

void LayoutTableCell::UpdateColAndRowSpanFlags() {
  has_col_span_ = ParseColSpanFromDOM(*this) != kDefaultSpan;
  has_rowspan_ = ParseRowSpanFromDOM(*this) != kDefaultSpan;
}

void LayoutTableCell::StyleDidChange(const ComputedStyle* old_style,
                                     const ComputedStyle& new_style) {
  if (LayoutTable* const table = Table()) {
    if (old_style &&
        (!old_style->BorderVisuallyEqual(new_style) ||
         old_style->GetWritingDirection() != new_style.GetWritingDirection())) {
      table->GridBordersChanged();
    }
  }
  LayoutBlockFlow::StyleDidChange(old_style, new_style);
}

void LayoutTableCell::WillBeRemovedFromTree() {
  if (LayoutTable* const table = Table()) {
    table->TableGridStructureChanged();
  }
  LayoutBlockFlow::WillBeRemovedFromTree();
}

LayoutBox* LayoutTableCell::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  return CreateAnonymousWithParent(*parent);
}

const char* LayoutTableCell::GetName() const {
  return "LayoutTableCell";
}

bool LayoutTableCell::CreatesNewFormattingContext() const {
  return true;
}

bool LayoutTableCell::CanMergeWith(const LayoutBoxModelObject& other) const {
  return other.IsTableCell();
}

PhysicalBoxStrut LayoutTableCell::BorderOutsets() const {
  if (PhysicalFragmentCount() && Table()->HasCollapsedBorders()) {
    return GetPhysicalFragment(0)->Borders();
  }
  return LayoutBlockFlow::BorderOutsets();
}

void LayoutTableCell::InvalidateLayoutResultCacheAfterMeasure() const {
  if (LayoutObject* const row = Parent()) {
    row->SetShouldSkipLayoutCache(true);
    if (LayoutObject* const section = row->Parent()) {
      section->SetShouldSkipLayoutCache(true);
    }
  }
}

}  // namespace mitto
