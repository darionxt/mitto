// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/fragment_item.h"

#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

FragmentItem::FragmentItem() = default;

FragmentItem::FragmentItem(const InlineItem& inline_item,
                           fonts::SharedShapeResult shape_result,
                           const TextOffsetRange& text_offset,
                           const PhysicalSize& size,
                           bool is_hidden_due_to_layout)
    : shape_result_(std::move(shape_result)),
      text_offset_(text_offset),
      rect_({PhysicalOffset(), size}),
      layout_object_(inline_item.GetLayoutObject()),
      type_(kText),
      sub_type_(static_cast<unsigned>(inline_item.TextType())),
      style_variant_(static_cast<unsigned>(inline_item.GetStyleVariant())),
      is_hidden_due_to_layout_(is_hidden_due_to_layout),
      text_direction_(static_cast<unsigned>(inline_item.Direction())) {
  static_assert(static_cast<unsigned>(ItemType::kMaxValue) < (1 << 3));
  static_assert(static_cast<unsigned>(TextItemType::kLayoutGenerated) <
                (1 << 3));
#if DCHECK_IS_ON()
  if (shape_result_) {
    DCHECK_EQ(shape_result_->data.StartIndex(), StartOffset());
    DCHECK_EQ(shape_result_->data.EndIndex(), EndOffset());
  }
#endif
  DCHECK_NE(TextType(), TextItemType::kLayoutGenerated);
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const LayoutObject& layout_object,
                           TextItemType text_type,
                           StyleVariant style_variant,
                           TextDirection direction,
                           fonts::SharedShapeResult shape_result,
                           std::u16string text_content,
                           const PhysicalSize& size,
                           bool is_hidden_due_to_layout)
    : shape_result_(std::move(shape_result)),
      generated_text_(std::move(text_content)),
      rect_({PhysicalOffset(), size}),
      layout_object_(&layout_object),
      type_(kGeneratedText),
      sub_type_(static_cast<unsigned>(text_type)),
      style_variant_(static_cast<unsigned>(style_variant)),
      is_hidden_due_to_layout_(is_hidden_due_to_layout),
      text_direction_(static_cast<unsigned>(direction)) {
  DCHECK(layout_object_);
  DCHECK_EQ(TextShapeResult()->StartIndex(), StartOffset());
  DCHECK_EQ(TextShapeResult()->EndIndex(), EndOffset());
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const PhysicalLineBoxFragment& line)
    : fragment_(&line),
      descendants_count_(1),
      rect_({PhysicalOffset(), line.Size()}),
      // Blink's ContainerLayoutObject(): the block that holds the line.
      layout_object_(line.GetSelfOrContainerLayoutObject()),
      type_(kLine),
      sub_type_(static_cast<unsigned>(line.GetLineBoxType())),
      style_variant_(static_cast<unsigned>(line.GetStyleVariant())),
      text_direction_(static_cast<unsigned>(line.BaseDirection())) {
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const PhysicalBoxFragment& box,
                           TextDirection resolved_direction)
    : fragment_(&box),
      descendants_count_(1),
      rect_({PhysicalOffset(), box.Size()}),
      layout_object_(box.GetLayoutObject()),
      type_(kBox),
      style_variant_(static_cast<unsigned>(box.GetStyleVariant())),
      text_direction_(static_cast<unsigned>(resolved_direction)) {
  DCHECK_EQ(IsFormattingContextRoot(), box.IsFormattingContextRoot());
}

// |type_| is left kInvalid until one of the constructors above makes the item.
FragmentItem::FragmentItem(LogicalLineItem&& line_item,
                           WritingMode writing_mode) {
  DCHECK(line_item.CanCreateFragmentItem());

  if (line_item.inline_item) {
    if (!line_item.text_content.empty()) [[unlikely]] {
      *this = FragmentItem(*line_item.inline_item->GetLayoutObject(),
                           line_item.inline_item->TextType(),
                           line_item.inline_item->GetStyleVariant(),
                           line_item.inline_item->Direction(),
                           std::move(line_item.shape_result),
                           std::move(line_item.text_content),
                           ToPhysicalSize(line_item.MarginSize(), writing_mode),
                           line_item.is_hidden_due_to_layout);
      return;
    }

    *this =
        FragmentItem(*line_item.inline_item, std::move(line_item.shape_result),
                     line_item.text_offset,
                     ToPhysicalSize(line_item.MarginSize(), writing_mode),
                     line_item.is_hidden_due_to_layout);
    return;
  }

  if (line_item.layout_result) {
    const auto& box_fragment =
        To<PhysicalBoxFragment>(line_item.layout_result->GetPhysicalFragment());
    *this = FragmentItem(box_fragment, line_item.ResolvedDirection());
    return;
  }

  if (line_item.layout_object) {
    const TextDirection direction = line_item.shape_result->data.Direction();
    *this = FragmentItem(
        *line_item.layout_object, TextItemType::kLayoutGenerated,
        line_item.style_variant, direction, std::move(line_item.shape_result),
        std::move(line_item.text_content),
        ToPhysicalSize(line_item.MarginSize(), writing_mode),
        line_item.is_hidden_due_to_layout);
    return;
  }

  // CanCreateFragmentItem()
  NOTREACHED();
}

FragmentItem::FragmentItem(const FragmentItem&) = default;
FragmentItem::FragmentItem(FragmentItem&&) = default;
FragmentItem& FragmentItem::operator=(const FragmentItem&) = default;
FragmentItem& FragmentItem::operator=(FragmentItem&&) = default;
FragmentItem::~FragmentItem() = default;

bool FragmentItem::IsInlineBox() const {
  if (Type() == kBox) {
    if (const PhysicalBoxFragment* box = BoxFragment()) {
      return box->IsInlineBox();
    }
    NOTREACHED();
  }
  return false;
}

bool FragmentItem::IsAtomicInline() const {
  if (Type() != kBox) {
    return false;
  }
  if (const PhysicalBoxFragment* box = BoxFragment()) {
    return box->IsAtomicInline();
  }
  return false;
}

bool FragmentItem::IsBlockInInline() const {
  switch (Type()) {
    case kBox:
    case kLine:
      if (fragment_) {
        return fragment_->IsBlockInInline();
      }
      return false;
    default:
      return false;
  }
}

bool FragmentItem::IsFloating() const {
  if (const PhysicalBoxFragment* box = BoxFragment()) {
    return box->IsFloating();
  }
  return false;
}

bool FragmentItem::IsEmptyLineBox() const {
  return GetLineBoxType() == LineBoxType::kEmptyLineBox;
}

bool FragmentItem::IsFormattingContextRoot() const {
  const PhysicalBoxFragment* box = BoxFragment();
  return box && box->IsFormattingContextRoot();
}

const ComputedStyle& FragmentItem::Style() const {
  return layout_object_->Style(UsesFirstLineStyle());
}

Node* FragmentItem::GetNode() const {
  return layout_object_->GetNode();
}

WritingMode FragmentItem::GetWritingMode() const {
  return Style().GetWritingMode();
}

void FragmentItem::SetDeltaToNextForSameLayoutObject(uint32_t delta) const {
  DCHECK_NE(Type(), kLine);
  delta_to_next_for_same_layout_object_ = delta;
}

const PhysicalBoxFragment* FragmentItem::BoxFragment() const {
  if (Type() == kBox) {
    return To<PhysicalBoxFragment>(fragment_.Get());
  }
  return nullptr;
}

const PhysicalLineBoxFragment* FragmentItem::LineBoxFragment() const {
  if (Type() == kLine) {
    return To<PhysicalLineBoxFragment>(fragment_.Get());
  }
  return nullptr;
}

const InlineBreakToken* FragmentItem::GetInlineBreakToken() const {
  if (const PhysicalLineBoxFragment* line_box = LineBoxFragment()) {
    return To<InlineBreakToken>(line_box->GetBreakToken());
  }
  NOTREACHED();
}

const fonts::ShapeResult* FragmentItem::TextShapeResult() const {
  DCHECK(IsText());
  return shape_result_ ? &shape_result_->data : nullptr;
}

TextOffsetRange FragmentItem::TextOffset() const {
  if (Type() == kText) {
    return text_offset_;
  }
  if (Type() == kGeneratedText) {
    return {0, static_cast<uint32_t>(generated_text_.size())};
  }
  NOTREACHED();
}

std::u16string_view FragmentItem::Text(const FragmentItems& items) const {
  if (Type() == kText) {
    return std::u16string_view(items.Text(UsesFirstLineStyle()))
        .substr(text_offset_.start, text_offset_.Length());
  }
  if (Type() == kGeneratedText) {
    return GeneratedText();
  }
  NOTREACHED();
}

TextDirection FragmentItem::BaseDirection() const {
  DCHECK_EQ(Type(), kLine);
  return static_cast<TextDirection>(text_direction_);
}

TextDirection FragmentItem::ResolvedDirection() const {
  DCHECK(IsText() || IsAtomicInline());
  return static_cast<TextDirection>(text_direction_);
}

void FragmentItem::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(fragment_);
  visitor->Trace(layout_object_);
}

}  // namespace mitto
