// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2004-2009, 2013 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/layout/layout_text.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/style/computed_style.h"
#include "mitto/text/character_break_iterator.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

// What `-webkit-text-security` shows for each letter, which is the character
// that a list marker of the same name is.
std::optional<char16_t> SecurityMask(ETextSecurity security) {
  switch (security) {
    case ETextSecurity::kNone:
      return std::nullopt;
    case ETextSecurity::kCircle:
      return u'\u25E6';
    case ETextSecurity::kDisc:
      return u'\u2022';
    case ETextSecurity::kSquare:
      return u'\u25A0';
  }
}

// Puts `mask` for each letter of `plain`, as a reader sees letters.
std::u16string SecureText(std::u16string_view plain,
                          char16_t mask,
                          text::TextOffsetMap& offset_map) {
  std::u16string secured;
  uint32_t offset = 0;
  while (offset < plain.size()) {
    const uint32_t cluster_size = text::LengthOfGraphemeCluster(plain, offset);
    secured += mask;
    offset += cluster_size;
    if (cluster_size != 1) {
      offset_map.Append(offset, static_cast<uint32_t>(secured.size()));
    }
  }
  return secured;
}

bool IsInlineFlowOrEmptyText(const LayoutObject& object) {
  if (object.IsLayoutInline()) {
    return true;
  }
  const auto* const text = DynamicTo<LayoutText>(object);
  return text && text->TransformedText().empty();
}

}  // namespace

LayoutText::LayoutText(Node* node, std::u16string text)
    : LayoutObject(node), original_text_(std::move(text)) {
  AddType(kText);
}

LayoutText::~LayoutText() = default;

// static
LayoutText* LayoutText::CreateAnonymous(
    Document& document,
    scoped_refptr<const ComputedStyle> style,
    std::u16string text) {
  auto* const object =
      bindings::MakeGarbageCollected<LayoutText>(nullptr, std::move(text));
  object->SetDocumentForAnonymous(document);
  object->SetStyle(std::move(style));
  return object;
}

const char* LayoutText::GetName() const {
  return "LayoutText";
}

uint32_t LayoutText::TextStartOffset() const {
  return 0;
}

std::u16string LayoutText::PlainText() const {
  const Node* const node = GetNode();
  const OffsetMapping* const mapping =
      node ? OffsetMapping::GetFor(this) : nullptr;
  if (!mapping) {
    return std::u16string();
  }
  // What Blink's OffsetMapping::GetText() gives.
  const std::u16string& text_content =
      FragmentItemsContainer()->GetInlineNodeData()->text_content;
  std::u16string result;
  for (const OffsetMappingUnit& unit : mapping->GetMappingUnitsForNode(*node)) {
    result.append(text_content, unit.TextContentStart(),
                  unit.TextContentEnd() - unit.TextContentStart());
  }
  return result;
}

void LayoutText::SetText(std::u16string text) {
  if (original_text_ == text) {
    return;
  }
  SetTextInternal(std::move(text));
  TextDidChange();
}

void LayoutText::SetTextInternal(std::u16string text) {
  original_text_ = std::move(text);
  UpdateTransformedText();
}

void LayoutText::PreviousTextMayHaveChanged() {
  if (Style().TextTransform() == ETextTransform::kCapitalize) {
    UpdateTransformedText();
    // The same text in another form, which keeps a part of a text where it is.
    LayoutText::TextDidChange();
  }
}

UChar32 LayoutText::PreviousCharacter() const {
  const LayoutObject* previous = PreviousInPreOrder();
  while (previous && (previous->IsOutOfFlowPositioned() ||
                      IsInlineFlowOrEmptyText(*previous))) {
    previous = previous->PreviousInPreOrder();
  }
  const auto* const text = DynamicTo<LayoutText>(previous);
  if (!text) {
    return ' ';
  }
  const std::u16string& previous_text = text->TransformedText();
  UChar32 character = 0;
  U16_GET(previous_text, 0, previous_text.size() - 1, previous_text.size(),
          character);
  return character;
}

void LayoutText::UpdateTransformedText() {
  transformed_ = nullptr;
  const ComputedStyle& style = Style();
  const std::optional<char16_t> mask = SecurityMask(style.TextSecurity());
  // The line break of a <br> stays one whatever the style.
  if (IsBR() || (style.TextTransform() == ETextTransform::kNone && !mask)) {
    return;
  }

  auto transformed = std::make_unique<Transformed>();
  transformed->text = style.ApplyTextTransform(
      original_text_, PreviousCharacter(), &transformed->offset_map);
  if (mask) {
    text::TextOffsetMap secured_map;
    std::u16string secured = SecureText(transformed->text, *mask, secured_map);
    if (!secured_map.IsEmpty()) {
      transformed->offset_map = text::TextOffsetMap(
          static_cast<uint32_t>(original_text_.size()), transformed->offset_map,
          static_cast<uint32_t>(transformed->text.size()), secured_map,
          static_cast<uint32_t>(secured.size()));
    }
    transformed->text = std::move(secured);
  }
  transformed_ = std::move(transformed);
}

void LayoutText::TextDidChange() {
  if (Parent()) {
    SetNeedsLayoutAndIntrinsicWidthsRecalc();
  }
  SetNeedsCollectInlines();
}

void LayoutText::StyleDidChange(const ComputedStyle* old_style,
                                const ComputedStyle& new_style) {
  LayoutObject::StyleDidChange(old_style, new_style);
  const ETextTransform old_transform =
      old_style ? old_style->TextTransform() : ETextTransform::kNone;
  const ETextSecurity old_security =
      old_style ? old_style->TextSecurity() : ETextSecurity::kNone;
  if (old_transform != new_style.TextTransform() ||
      old_security != new_style.TextSecurity() ||
      (old_transform != ETextTransform::kNone &&
       old_style->GetFontDescription().locale !=
           new_style.GetFontDescription().locale)) {
    UpdateTransformedText();
    LayoutText::TextDidChange();
  }
  SetNeedsCollectInlines();
  SetIsHorizontalWritingMode(new_style.IsHorizontalWritingMode());
}

LayoutBR::LayoutBR(Node* node) : LayoutText(node, u"\n") {
  AddType(kBR);
}

const char* LayoutBR::GetName() const {
  return "LayoutBR";
}

LayoutWordBreak::LayoutWordBreak(Node* node)
    : LayoutText(node, std::u16string()) {
  AddType(kWordBreak);
}

const char* LayoutWordBreak::GetName() const {
  return "LayoutWordBreak";
}

bool LayoutText::HasInlineFragments() const {
  if (IsInInlineFormattingContext()) {
    return first_fragment_item_index_ != 0u;
  }
  return false;
}

uint32_t LayoutText::FirstInlineFragmentItemIndex() const {
  return first_fragment_item_index_;
}

void LayoutText::ClearFirstInlineFragmentItemIndex() {
  CHECK(IsInInlineFormattingContext());
  first_fragment_item_index_ = 0u;
}

void LayoutText::SetFirstInlineFragmentItemIndex(uint32_t index) {
  CHECK(IsInInlineFormattingContext());
  DCHECK_NE(index, 0u);
  first_fragment_item_index_ = index;
}

template <typename PhysicalRectCollector>
void LayoutText::CollectLineBoxRects(const PhysicalRectCollector& yield,
                                     ClippingOption option) const {
  if (IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveTo(*this);
    for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
      if (option != ClippingOption::kNoClipping) [[unlikely]] {
        DCHECK_EQ(option, ClippingOption::kClipToEllipsis);
        if (cursor.Current().IsHiddenDueToLayout()) {
          continue;
        }
      }
      yield(cursor.Current().RectInContainerFragment());
    }
    return;
  }
}

PhysicalOffset LayoutText::FirstLineBoxTopLeft() const {
  if (IsInInlineFormattingContext()) {
    // TODO(kojii): Some clients call this against dirty-tree, but NG fragments
    // are not safe to read for dirty-tree. crbug.com/963103
    if (!IsFirstInlineFragmentSafe()) [[unlikely]] {
      return PhysicalOffset();
    }
    InlineCursor cursor;
    cursor.MoveTo(*this);
    return cursor ? cursor.Current().OffsetInContainerFragment()
                  : PhysicalOffset();
  }
  return PhysicalOffset();
}

PhysicalRect LayoutText::PhysicalLinesBoundingBox() const {
  PhysicalRect result;
  CollectLineBoxRects(
      [&result](const PhysicalRect& r) { result.UniteIfNonZero(r); });
  // Some callers expect correct offset even if the rect is empty.
  if (result == PhysicalRect()) {
    result.offset = FirstLineBoxTopLeft();
  }
  // Note: |result.offset| is relative to container fragment.
  const auto* const text_combine = DynamicTo<LayoutTextCombine>(Parent());
  if (text_combine) [[unlikely]] {
    return text_combine->AdjustRectForBoundingBox(result);
  }
  return result;
}

}  // namespace mitto
