// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_item.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// Whether one end of an inline box takes no room, so that it keeps no empty
// line.
bool IsInlineBoxEdgeEmpty(const LayoutObject& box,
                          int border,
                          const Length& padding,
                          const Length& margin) {
  if (border || !padding.IsZero()) {
    return false;
  }
  // Non-zero margin can prevent "empty" only in non-quirks mode.
  // https://quirks.spec.whatwg.org/#the-line-height-calculation-quirk
  return margin.IsZero() || !box.GetDocument().InNoQuirksMode();
}

}  // namespace

InlineItem::InlineItem(InlineItemType type,
                       uint32_t start,
                       uint32_t end,
                       LayoutObject* layout_object)
    : start_offset_(start),
      end_offset_(end),
      layout_object_(layout_object),
      type_(type) {
  DCHECK_GE(end, start);
  ComputeBoxProperties();
}

InlineItem::InlineItem(const InlineItem&) = default;

InlineItem::~InlineItem() = default;

void InlineItem::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_object_);
}

void InlineItem::ComputeBoxProperties() {
  switch (type_) {
    case kText:
    case kAtomicInline:
    case kControl:
    // It can't be determined until this item is laid out. |false| is a safer
    // approximation.
    case kBlockInInline:
      return;

    case kOpenTag:
      DCHECK(layout_object_->IsLayoutInline());
      is_empty_item_ = IsInlineBoxEdgeEmpty(
          *layout_object_, Style().LogicalBorderWidths().InlineStart(),
          Style().LogicalPaddings().InlineStart(),
          Style().LogicalMargins().InlineStart());
      return;

    case kCloseTag:
      DCHECK(layout_object_->IsLayoutInline());
      is_empty_item_ = IsInlineBoxEdgeEmpty(
          *layout_object_, Style().LogicalBorderWidths().InlineEnd(),
          Style().LogicalPaddings().InlineEnd(),
          Style().LogicalMargins().InlineEnd());
      return;

    case kFloating:
    case kOutOfFlowPositioned:
      is_block_level_ = true;
      is_empty_item_ = true;
      return;

    case kListMarker:
    case kBidiControl:
    case kOpenRubyColumn:
    case kCloseRubyColumn:
    case kRubyLinePlaceholder:
      is_empty_item_ = true;
      return;
  }
}

// static
size_t InlineItem::SetBidiLevel(InlineItems& items,
                                size_t index,
                                uint32_t end_offset,
                                UBiDiLevel level,
                                size_t num_out_of_flow) {
  const auto set_level = [&](InlineItem& item) {
    item.SetBidiLevel(level);
    if (num_out_of_flow && item.IsFloatingOrOutOfFlowPositioned()) {
      --num_out_of_flow;
    }
  };

  set_level(*items[index]);
  while (items[index]->end_offset_ < end_offset) {
    set_level(*items[++index]);
  }

  // If `end_offset` is in the middle of an `InlineItem`, split it.
  if (items[index]->end_offset_ > end_offset) {
    Split(items, index, end_offset);
    return index + 1;
  }

  // Let trailing items have the same bidi-level as the previous item.
  for (++index; index < items.size(); ++index) {
    InlineItem& item = *items[index];
    if (item.Length() || (item.Type() != kCloseTag && !num_out_of_flow)) {
      break;
    }
    set_level(item);
  }
  DCHECK_EQ(num_out_of_flow, 0u);
  return index;
}

// static
void InlineItem::Split(InlineItems& items, size_t index, uint32_t offset) {
  InlineItem& source = *items[index];
  DCHECK_GT(offset, source.start_offset_);
  DCHECK_LT(offset, source.end_offset_);
  source.shape_result_ = nullptr;
  auto* const rest = bindings::MakeGarbageCollected<InlineItem>(source);
  source.end_offset_ = offset;
  rest->start_offset_ = offset;
  items.insert(index + 1, rest);
}

bool InlineItem::ShouldCreateBoxFragment() const {
  if (Type() == kOpenTag || Type() == kCloseTag) {
    return To<LayoutInline>(layout_object_.Get())->ShouldCreateBoxFragment();
  }
  DCHECK_EQ(Type(), kAtomicInline);
  return false;
}

bool InlineItem::IsImage() const {
  // Blink makes a LayoutImage for an image, an image button, a <video> and an
  // <audio>, and for an <object> or <embed> whose resource is an image, which
  // mitto does not load.
  const LayoutObject* const object = GetLayoutObject();
  if (!object || !object->IsLayoutReplaced()) {
    return false;
  }
  const Node* const node = object->GetNode();
  if (!node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  return element.HasHTMLTagName(u"img") || element.HasHTMLTagName(u"input") ||
         element.HasHTMLTagName(u"video") || element.HasHTMLTagName(u"audio");
}

void InlineItem::UpdateIndex(InlineItems& items) {
  for (size_t index = 0; index < items.size(); ++index) {
    items[index]->index_ = static_cast<uint32_t>(index);
  }
}

#if DCHECK_IS_ON()
void InlineItem::CheckTextType(std::u16string_view text_content) const {
  switch (Length() ? text_content[StartOffset()] : u'\0') {
    case u'\n':
      DCHECK_EQ(Length(), 1u);
      DCHECK_EQ(Type(), kControl);
      DCHECK(IsForcedLineBreak());
      break;
    case u'\t':
      DCHECK_EQ(Type(), kControl);
      DCHECK(TextType() == TextItemType::kFlowControl);
      break;
    case u'\r':
    case u'\f':
    case u'\u200B':
      if (Type() == kControl) {
        DCHECK_EQ(Length(), 1u);
        DCHECK(TextType() == TextItemType::kFlowControl);
      } else {
        DCHECK_EQ(Type(), kText);
        DCHECK(TextType() == TextItemType::kNormal);
      }
      break;
    default:
      DCHECK_NE(Type(), kControl);
      DCHECK(TextType() == TextItemType::kNormal);
      break;
  }
}
#endif

}  // namespace mitto
