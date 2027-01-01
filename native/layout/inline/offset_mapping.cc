// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/offset_mapping.h"

#include <algorithm>
#include <functional>
#include <ranges>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text_fragment.h"

namespace mitto {

OffsetMappingUnit::OffsetMappingUnit(OffsetMappingUnitType type,
                                     const LayoutObject& layout_object,
                                     uint32_t dom_start,
                                     uint32_t dom_end,
                                     uint32_t text_content_start,
                                     uint32_t text_content_end)
    : type_(type),
      layout_object_(&layout_object),
      dom_start_(dom_start),
      dom_end_(dom_end),
      text_content_start_(text_content_start),
      text_content_end_(text_content_end) {
  DCHECK_LE(dom_start, dom_end);
  DCHECK_LE(text_content_start, text_content_end);
}

void OffsetMappingUnit::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_object_);
}

const Node* OffsetMappingUnit::GetNode() const {
  if (const auto* const text_fragment =
          DynamicTo<LayoutTextFragment>(layout_object_.Get())) {
    return text_fragment->AssociatedTextNode();
  }
  return layout_object_->GetNode();
}

bool OffsetMappingUnit::Concatenate(const OffsetMappingUnit& other) {
  if (layout_object_ != other.layout_object_ || type_ != other.type_ ||
      dom_end_ != other.dom_start_ ||
      text_content_end_ != other.text_content_start_) {
    return false;
  }
  // Don't merge first letter and remaining text
  if (const auto* const text_fragment =
          DynamicTo<LayoutTextFragment>(layout_object_.Get())) {
    // TODO(layout-dev): Fix offset calculation for text-transform
    if (text_fragment->IsRemainingTextLayoutObject() &&
        other.dom_start_ == text_fragment->TextStartOffset()) {
      return false;
    }
  }
  dom_end_ = other.dom_end_;
  text_content_end_ = other.text_content_end_;
  return true;
}

uint32_t OffsetMappingUnit::ConvertDOMOffsetToTextContent(
    uint32_t offset) const {
  DCHECK_GE(offset, dom_start_);
  DCHECK_LE(offset, dom_end_);
  // DOM start is always mapped to text content start.
  if (offset == dom_start_) {
    return text_content_start_;
  }
  // DOM end is always mapped to text content end.
  if (offset == dom_end_) {
    return text_content_end_;
  }
  return std::min(offset - dom_start_ + text_content_start_, text_content_end_);
}

uint32_t OffsetMappingUnit::ConvertTextContentToFirstDOMOffset(
    uint32_t offset) const {
  DCHECK_GE(offset, text_content_start_);
  DCHECK_LE(offset, text_content_end_);
  // Always return DOM start for collapsed units.
  if (text_content_start_ == text_content_end_) {
    return dom_start_;
  }
  if (type_ == OffsetMappingUnitType::kIdentity) {
    return dom_start_ + offset - text_content_start_;
  }
  // Handle expanded mapping.
  return offset < text_content_end_ ? dom_start_ : dom_end_;
}

uint32_t OffsetMappingUnit::ConvertTextContentToLastDOMOffset(
    uint32_t offset) const {
  DCHECK_GE(offset, text_content_start_);
  DCHECK_LE(offset, text_content_end_);
  // Always return DOM end for collapsed units.
  if (text_content_start_ == text_content_end_) {
    return dom_end_;
  }
  // In a non-collapsed unit, mapping between DOM and text content offsets is
  // one-to-one. Reuse existing code.
  return ConvertTextContentToFirstDOMOffset(offset);
}

OffsetMapping::OffsetMapping(HeapValueVector<OffsetMappingUnit> units)
    : units_(std::move(units)) {
  for (size_t start = 0; start < units_.size();) {
    const Node* const node = units_[start].GetNode();
    size_t end = start + 1;
    while (end < units_.size() && units_[end].GetNode() == node) {
      ++end;
    }
    if (node) {
      ranges_.push_back({.node = node, .start = start, .size = end - start});
    }
    start = end;
  }
  const auto node_of = [](const UnitRange& range) { return range.node.Get(); };
  std::ranges::sort(ranges_, std::ranges::less(), node_of);
  // Units of the same node should be consecutive in the mapping function,
  // If not, the layout structure should be already broken.
  DCHECK(std::ranges::adjacent_find(ranges_, std::ranges::equal_to(),
                                    node_of) == ranges_.end());
}

OffsetMapping::~OffsetMapping() = default;

// static
const OffsetMapping* OffsetMapping::GetFor(const LayoutObject* layout_object) {
  if (!layout_object) {
    return nullptr;
  }
  LayoutBlockFlow* context = layout_object->FragmentItemsContainer();
  if (!context) {
    return nullptr;
  }
  return InlineNode::GetOffsetMapping(context);
}

void OffsetMapping::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(units_);
  visitor->Trace(ranges_);
}

void OffsetMapping::UnitRange::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node);
}

base::span<const OffsetMappingUnit> OffsetMapping::GetMappingUnitsForNode(
    const Node& node) const {
  const auto it = std::ranges::lower_bound(
      ranges_, &node, std::ranges::less(),
      [](const UnitRange& range) { return range.node.Get(); });
  if (it == ranges_.end() || it->node != &node) {
    return {};
  }
  return GetUnits().subspan(it->start, it->size);
}

const OffsetMappingUnit* OffsetMapping::GetMappingUnitForPosition(
    const Node& node,
    uint32_t offset) const {
  const base::span<const OffsetMappingUnit> units =
      GetMappingUnitsForNode(node);
  // Find the last unit where unit.dom_start <= offset
  const auto next = std::ranges::upper_bound(units, offset, std::less<>(),
                                             &OffsetMappingUnit::DOMStart);
  if (next == units.begin()) {
    return nullptr;
  }
  const OffsetMappingUnit& unit = *std::prev(next);
  return unit.DOMEnd() < offset ? nullptr : &unit;
}

HeapValueVector<OffsetMappingUnit> OffsetMapping::GetMappingUnitsForDOMRange(
    const Node& node,
    uint32_t start_offset,
    uint32_t end_offset) const {
  HeapValueVector<OffsetMappingUnit> result;
  const base::span<const OffsetMappingUnit> units =
      GetMappingUnitsForNode(node);
  // Find the first unit where unit.dom_end >= start_offset
  for (auto unit = std::ranges::lower_bound(units, start_offset, std::less<>(),
                                            &OffsetMappingUnit::DOMEnd);
       unit != units.end() && unit->DOMStart() <= end_offset; ++unit) {
    // If the unit isn't fully within the range, create a new unit that's
    // within the range.
    const uint32_t clamped_start = std::max(unit->DOMStart(), start_offset);
    const uint32_t clamped_end = std::min(unit->DOMEnd(), end_offset);
    result.emplace_back(unit->GetType(), unit->GetLayoutObject(), clamped_start,
                        clamped_end,
                        unit->ConvertDOMOffsetToTextContent(clamped_start),
                        unit->ConvertDOMOffsetToTextContent(clamped_end));
  }
  return result;
}

std::optional<uint32_t> OffsetMapping::GetTextContentOffset(
    const Node& node,
    uint32_t offset) const {
  const OffsetMappingUnit* const unit = GetMappingUnitForPosition(node, offset);
  if (!unit) {
    return std::nullopt;
  }
  return unit->ConvertDOMOffsetToTextContent(offset);
}

std::optional<uint32_t> OffsetMapping::StartOfNextNonCollapsedContent(
    const Node& node,
    uint32_t offset) const {
  if (!GetMappingUnitForPosition(node, offset)) {
    return std::nullopt;
  }
  for (const OffsetMappingUnit& unit : GetMappingUnitsForNode(node)) {
    if (unit.DOMEnd() > offset && !unit.IsCollapsed()) {
      return std::max(offset, unit.DOMStart());
    }
  }
  return std::nullopt;
}

std::optional<uint32_t> OffsetMapping::EndOfLastNonCollapsedContent(
    const Node& node,
    uint32_t offset) const {
  if (!GetMappingUnitForPosition(node, offset)) {
    return std::nullopt;
  }
  for (const OffsetMappingUnit& unit :
       std::views::reverse(GetMappingUnitsForNode(node))) {
    if (unit.DOMStart() < offset && !unit.IsCollapsed()) {
      return std::min(offset, unit.DOMEnd());
    }
  }
  return std::nullopt;
}

bool OffsetMapping::IsBeforeNonCollapsedContent(const Node& node,
                                                uint32_t offset) const {
  const OffsetMappingUnit* const unit = GetMappingUnitForPosition(node, offset);
  return unit && offset < unit->DOMEnd() && !unit->IsCollapsed();
}

bool OffsetMapping::IsAfterNonCollapsedContent(const Node& node,
                                               uint32_t offset) const {
  if (!offset) {
    return false;
  }
  // In case we have one unit ending at `offset` and another starting at
  // `offset`, we need to find the former. Hence, search with `offset - 1`.
  const OffsetMappingUnit* const unit =
      GetMappingUnitForPosition(node, offset - 1);
  return unit && offset > unit->DOMStart() && !unit->IsCollapsed();
}

base::span<const OffsetMappingUnit>
OffsetMapping::GetMappingUnitsForTextContentOffsetRange(uint32_t start,
                                                        uint32_t end) const {
  DCHECK_LE(start, end);
  const base::span<const OffsetMappingUnit> units = GetUnits();
  // Find the first unit where unit.text_content_end > start
  const auto first = std::ranges::upper_bound(
      units, start, std::less<>(), &OffsetMappingUnit::TextContentEnd);
  // Find the next of the last unit where unit.text_content_start < end
  const auto last = std::ranges::lower_bound(
      units, end, std::less<>(), &OffsetMappingUnit::TextContentStart);
  if (first >= last) {
    return {};
  }
  return units.subspan(static_cast<size_t>(first - units.begin()),
                       static_cast<size_t>(last - first));
}

std::optional<OffsetMapping::DOMPosition> OffsetMapping::GetFirstPosition(
    uint32_t offset) const {
  const base::span<const OffsetMappingUnit> units = GetUnits();
  // Find the first unit where |unit.TextContentEnd() >= offset|
  for (auto unit = std::ranges::lower_bound(units, offset, std::less<>(),
                                            &OffsetMappingUnit::TextContentEnd);
       unit != units.end() && unit->TextContentStart() <= offset; ++unit) {
    // Skip CSS generated content, e.g. "content" property in ::before/::after.
    if (const Node* const node = unit->GetNode()) {
      return DOMPosition{
          .node = node,
          .offset = unit->ConvertTextContentToFirstDOMOffset(offset)};
    }
  }
  return std::nullopt;
}

std::optional<OffsetMapping::DOMPosition> OffsetMapping::GetLastPosition(
    uint32_t offset) const {
  const base::span<const OffsetMappingUnit> units = GetUnits();
  // Find the last unit where |unit.TextContentStart() <= offset|
  for (auto next = std::ranges::upper_bound(
           units, offset, std::less<>(), &OffsetMappingUnit::TextContentStart);
       next != units.begin(); --next) {
    const OffsetMappingUnit& unit = *std::prev(next);
    if (unit.TextContentEnd() < offset) {
      break;
    }
    // Skip CSS generated content, e.g. "content" property in ::before/::after.
    if (const Node* const node = unit.GetNode()) {
      return DOMPosition{
          .node = node,
          .offset = unit.ConvertTextContentToLastDOMOffset(offset)};
    }
  }
  return std::nullopt;
}

}  // namespace mitto
