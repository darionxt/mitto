// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/logical_line_item.h"

#include <ostream>

#include "base/check_op.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/physical_fragment.h"

namespace mitto {

LogicalLineItem::LogicalLineItem() = default;

LogicalLineItem::LogicalLineItem(LayoutUnit block_offset, LayoutUnit block_size)
    : rect(LayoutUnit(), block_offset, LayoutUnit(), block_size) {}

LogicalLineItem::LogicalLineItem(UBiDiLevel bidi_level)
    : bidi_level(bidi_level) {}

LogicalLineItem::LogicalLineItem(const LayoutResult* layout_result,
                                 const LogicalRect& rect,
                                 uint32_t children_count,
                                 UBiDiLevel bidi_level)
    : layout_result(layout_result),
      rect(rect),
      children_count(children_count),
      bidi_level(bidi_level) {}

LogicalLineItem::LogicalLineItem(const LayoutResult* layout_result,
                                 LogicalOffset offset,
                                 LayoutUnit inline_size,
                                 uint32_t children_count,
                                 UBiDiLevel bidi_level)
    : layout_result(layout_result),
      rect(offset, LogicalSize()),
      inline_size(inline_size),
      children_count(children_count),
      bidi_level(bidi_level) {}

LogicalLineItem::LogicalLineItem(const InlineItem& inline_item,
                                 InlineItemResult& item_result,
                                 const TextOffsetRange& text_offset,
                                 LayoutUnit block_offset,
                                 LayoutUnit inline_size,
                                 LayoutUnit text_height,
                                 UBiDiLevel bidi_level)
    : inline_item(&inline_item),
      shape_result(item_result.shape_result),
      text_offset(text_offset),
      rect(LayoutUnit(), block_offset, LayoutUnit(), text_height),
      inline_size(inline_size),
      bidi_level(bidi_level),
      has_only_bidi_trailing_spaces(item_result.has_only_bidi_trailing_spaces) {
}

LogicalLineItem::LogicalLineItem(const InlineItem& inline_item,
                                 fonts::SharedShapeResult shape_result,
                                 const TextOffsetRange& text_offset,
                                 LayoutUnit block_offset,
                                 LayoutUnit inline_size,
                                 LayoutUnit text_height,
                                 UBiDiLevel bidi_level)
    : inline_item(&inline_item),
      shape_result(std::move(shape_result)),
      text_offset(text_offset),
      rect(LayoutUnit(), block_offset, LayoutUnit(), text_height),
      inline_size(inline_size),
      bidi_level(bidi_level) {}

LogicalLineItem::LogicalLineItem(const InlineItem& inline_item,
                                 fonts::SharedShapeResult shape_result,
                                 std::u16string text_content,
                                 LayoutUnit block_offset,
                                 LayoutUnit inline_size,
                                 LayoutUnit text_height,
                                 UBiDiLevel bidi_level)
    : inline_item(&inline_item),
      shape_result(std::move(shape_result)),
      text_offset({this->shape_result->data.StartIndex(),
                   this->shape_result->data.EndIndex()}),
      text_content(std::move(text_content)),
      rect(LayoutUnit(), block_offset, LayoutUnit(), text_height),
      inline_size(inline_size),
      bidi_level(bidi_level) {}

LogicalLineItem::LogicalLineItem(const LayoutObject& layout_object,
                                 StyleVariant style_variant,
                                 fonts::SharedShapeResult shape_result,
                                 std::u16string text_content,
                                 const LogicalRect& rect,
                                 UBiDiLevel bidi_level)
    : shape_result(std::move(shape_result)),
      text_offset({this->shape_result->data.StartIndex(),
                   this->shape_result->data.EndIndex()}),
      text_content(std::move(text_content)),
      layout_object(&layout_object),
      style_variant(style_variant),
      rect(rect),
      inline_size(rect.size.inline_size),
      bidi_level(bidi_level) {}

LogicalLineItem::LogicalLineItem(const LogicalLineItem& source_item,
                                 fonts::SharedShapeResult shape_result,
                                 const TextOffsetRange& text_offset)
    : inline_item(source_item.inline_item),
      shape_result(std::move(shape_result)),
      text_offset(text_offset),
      text_content(source_item.text_content),
      rect(source_item.rect),
      inline_size(
          LayoutUnit::FromRawValue(this->shape_result->data.LayoutWidth())),
      bidi_level(source_item.bidi_level) {}

LogicalLineItem::LogicalLineItem(const LogicalLineItem&) = default;
LogicalLineItem::LogicalLineItem(LogicalLineItem&&) noexcept = default;
LogicalLineItem& LogicalLineItem::operator=(const LogicalLineItem&) = default;
LogicalLineItem& LogicalLineItem::operator=(LogicalLineItem&&) noexcept =
    default;
LogicalLineItem::~LogicalLineItem() = default;

LogicalLineItem LogicalLineItem::OutOfFlowPositioned(
    const InlineItem& inline_item,
    WritingDirectionMode container_writing_direction) {
  LogicalLineItem line_item;
  line_item.out_of_flow_positioned_box = inline_item.GetLayoutObject();
  line_item.bidi_level = inline_item.BidiLevel();
  line_item.container_writing_direction = container_writing_direction;
  return line_item;
}

LogicalLineItem LogicalLineItem::PositionedFloat(
    const InlineItem& inline_item,
    const InlineItemResult::OptionalPositionedFloat& positioned_float) {
  DCHECK(positioned_float->layout_result);
  LogicalLineItem line_item;
  line_item.layout_result = positioned_float->layout_result;
  line_item.bfc_offset = positioned_float->bfc_offset;
  line_item.bidi_level = inline_item.BidiLevel();
  return line_item;
}

LogicalLineItem LogicalLineItem::UnpositionedFloat(
    const InlineItem& inline_item,
    InlineItemTextIndex item_index) {
  LogicalLineItem line_item;
  line_item.unpositioned_float = inline_item.GetLayoutObject();
  line_item.bidi_level = inline_item.BidiLevel();
  line_item.item_index = item_index;
  return line_item;
}

bool LogicalLineItem::IsOpaqueToBidiReordering() const {
  if (IsPlaceholder()) {
    return true;
  }
  // Skip all inline boxes. Fragments for inline boxes maybe created earlier
  // if they have no children.
  if (layout_result) {
    const LayoutObject* object =
        layout_result->GetPhysicalFragment().GetLayoutObject();
    DCHECK(object);
    if (object->IsLayoutInline()) {
      return true;
    }
  }
  return false;
}

const LayoutObject* LogicalLineItem::GetLayoutObject() const {
  if (inline_item) {
    return inline_item->GetLayoutObject();
  }
  if (const PhysicalFragment* fragment = GetPhysicalFragment()) {
    return fragment->GetLayoutObject();
  }
  return nullptr;
}

LayoutObject* LogicalLineItem::GetMutableLayoutObject() const {
  if (inline_item) {
    return inline_item->GetLayoutObject();
  }
  if (const PhysicalFragment* fragment = GetPhysicalFragment()) {
    return fragment->GetMutableLayoutObject();
  }
  return nullptr;
}

const Node* LogicalLineItem::GetNode() const {
  if (const LayoutObject* object = GetLayoutObject()) {
    return object->GetNode();
  }
  return nullptr;
}

const ComputedStyle* LogicalLineItem::Style() const {
  if (const PhysicalFragment* fragment = GetPhysicalFragment()) {
    return &fragment->Style();
  }
  if (inline_item) {
    return &inline_item->Style();
  }
  return nullptr;
}

void LogicalLineItem::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(inline_item);
  visitor->Trace(layout_result);
  visitor->Trace(layout_object);
  visitor->Trace(out_of_flow_positioned_box);
  visitor->Trace(unpositioned_float);
}

std::ostream& operator<<(std::ostream& stream, const LogicalLineItem& item) {
  stream << "LogicalLineItem(";
  if (item.IsPlaceholder()) {
    stream << " placeholder";
  }
  stream << " inline_size=" << item.inline_size;
  if (item.inline_item) {
    stream << " type=" << static_cast<int>(item.inline_item->Type()) << " "
           << item.StartOffset() << "-" << item.EndOffset();
  }
  stream << ")";
  return stream;
}

LogicalLineItems::LogicalLineItems() = default;

LogicalLineItems::~LogicalLineItems() = default;

LogicalLineItem* LogicalLineItems::FirstInFlowChild() {
  for (LogicalLineItem& child : children_) {
    if (child.HasInFlowFragment()) {
      return &child;
    }
  }
  return nullptr;
}

LogicalLineItem* LogicalLineItems::LastInFlowChild() {
  for (uint32_t index = size(); index--;) {
    LogicalLineItem& child = children_[index];
    if (child.HasInFlowFragment()) {
      return &child;
    }
  }
  return nullptr;
}

const LayoutResult* LogicalLineItems::BlockInInlineLayoutResult() const {
  for (const LogicalLineItem& item : children_) {
    if (item.layout_result &&
        item.layout_result->GetPhysicalFragment().IsBlockInInline()) {
      return item.layout_result.Get();
    }
  }
  return nullptr;
}

void LogicalLineItems::InsertChild(uint32_t index, LogicalLineItem&& item) {
  WillInsertChild(index);
  children_.insert(index, std::move(item));
}

void LogicalLineItems::InsertChild(uint32_t index,
                                   const LayoutResult* layout_result,
                                   const LogicalRect& rect,
                                   uint32_t children_count) {
  WillInsertChild(index);
  children_.insert(index, LogicalLineItem(layout_result, rect, children_count,
                                          /* bidi_level */ 0));
}

void LogicalLineItems::WillInsertChild(uint32_t insert_before) {
  uint32_t index = 0;
  for (LogicalLineItem& child : children_) {
    if (index >= insert_before) {
      break;
    }
    if (child.children_count && index + child.children_count > insert_before) {
      ++child.children_count;
    }
    ++index;
  }
}

void LogicalLineItems::MoveInInlineDirection(LayoutUnit delta) {
  for (LogicalLineItem& child : children_) {
    child.rect.offset.inline_offset += delta;
  }
}

void LogicalLineItems::MoveInInlineDirection(LayoutUnit delta,
                                             uint32_t start,
                                             uint32_t end) {
  for (uint32_t index = start; index < end; index++) {
    children_[index].rect.offset.inline_offset += delta;
  }
}

void LogicalLineItems::MoveInBlockDirection(LayoutUnit delta) {
  for (LogicalLineItem& child : children_) {
    child.rect.offset.block_offset += delta;
  }
}

void LogicalLineItems::MoveInBlockDirection(LayoutUnit delta,
                                            uint32_t start,
                                            uint32_t end) {
  for (uint32_t index = start; index < end; index++) {
    children_[index].rect.offset.block_offset += delta;
  }
}

void LogicalLineItems::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
}

}  // namespace mitto
