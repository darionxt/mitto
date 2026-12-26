// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_cursor.h"

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto {

namespace {

// Blink's `Character::IsBidiControl()` reads the property from its table of
// ICU's data.
bool IsBidiControl(std::u16string_view string) {
  return string.length() == 1 &&
         u_hasBinaryProperty(string[0], UCHAR_BIDI_CONTROL);
}

}  // namespace

void InlineCursor::SetRoot(const PhysicalBoxFragment& box_fragment,
                           const FragmentItems& fragment_items,
                           ItemsSpan items) {
  DCHECK_EQ(box_fragment.Items(), &fragment_items);
  DCHECK(items.data() || !items.size());
  root_box_fragment_ = &box_fragment;
  fragment_items_ = &fragment_items;
  items_ = items;
  DCHECK(fragment_items_->IsSubSpan(items_));
  MoveToItem(items_.begin());
}

void InlineCursor::SetRoot(const PhysicalBoxFragment& box_fragment,
                           const FragmentItems& items) {
  SetRoot(box_fragment, items, items.Items());
}

bool InlineCursor::TrySetRootFragmentItems() {
  DCHECK(root_block_flow_);
  DCHECK(!fragment_items_ || fragment_items_->Equals(items_));
  if (!root_block_flow_->MayHaveFragmentItems()) [[unlikely]] {
#if EXPENSIVE_DCHECKS_ARE_ON()
    DCHECK(!root_block_flow_->HasFragmentItems());
#endif
    fragment_index_ = max_fragment_index_ + 1;
    return false;
  }
  for (; fragment_index_ <= max_fragment_index_; IncrementFragmentIndex()) {
    const PhysicalBoxFragment* fragment =
        root_block_flow_->GetPhysicalFragment(fragment_index_);
    DCHECK(fragment);
    if (const FragmentItems* items = fragment->Items()) {
      SetRoot(*fragment, *items);
      return true;
    }
  }
  return false;
}

void InlineCursor::SetRoot(const LayoutBlockFlow& block_flow) {
  DCHECK(!HasRoot());

  if (const uint32_t fragment_count =
          base::checked_cast<uint32_t>(block_flow.PhysicalFragmentCount())) {
    root_block_flow_ = &block_flow;
    max_fragment_index_ = fragment_count - 1;
    ResetFragmentIndex();
    if (TrySetRootFragmentItems()) {
      return;
    }
  }

  // We reach here in case of |ScrollANchor::NotifyBeforeLayout()| via
  // |LayoutText::PhysicalLinesBoundingBox()|
  // See external/wpt/css/css-scroll-anchoring/wrapped-text.html
}

InlineCursor::InlineCursor(const LayoutBlockFlow& block_flow) {
  SetRoot(block_flow);
}

InlineCursor::InlineCursor(const PhysicalBoxFragment& box_fragment,
                           const FragmentItems& fragment_items,
                           ItemsSpan items) {
  SetRoot(box_fragment, fragment_items, items);
}

InlineCursor::InlineCursor(const PhysicalBoxFragment& box_fragment,
                           const FragmentItems& items) {
  SetRoot(box_fragment, items);
}

InlineCursor::InlineCursor(const PhysicalBoxFragment& box_fragment) {
  if (const FragmentItems* items = box_fragment.Items()) {
    SetRoot(box_fragment, *items);
  }
}

InlineCursor::InlineCursor(const InlineBackwardCursor& backward_cursor)
    : InlineCursor(backward_cursor.cursor_) {
  MoveTo(backward_cursor.Current());
}

bool InlineCursor::operator==(const InlineCursor& other) const {
  if (current_.item_ != other.current_.item_) {
    return false;
  }
  DCHECK_EQ(items_.data(), other.items_.data());
  DCHECK_EQ(items_.size(), other.items_.size());
  DCHECK_EQ(fragment_items_, other.fragment_items_);
  DCHECK(current_.item_iter_ == other.current_.item_iter_);
  return true;
}

const LayoutBlockFlow* InlineCursor::GetLayoutBlockFlow() const {
  DCHECK_EQ(HasRoot(), !!root_box_fragment_);
  if (root_box_fragment_) {
    const LayoutObject* layout_object =
        root_box_fragment_->GetSelfOrContainerLayoutObject();
    DCHECK(layout_object);
    return To<LayoutBlockFlow>(layout_object);
  }
  NOTREACHED();
}

bool InlineCursorPosition::HasChildren() const {
  if (item_) {
    return item_->HasChildren();
  }
  NOTREACHED();
}

InlineCursor InlineCursor::CursorForDescendants() const {
  if (current_.item_) {
    unsigned descendants_count = current_.item_->DescendantsCount();
    if (descendants_count > 1) {
      DCHECK(root_box_fragment_);
      DCHECK(fragment_items_);
      return InlineCursor(*root_box_fragment_, *fragment_items_,
                          items_.subspan(ToSpanIndex(current_.item_iter_) + 1,
                                         descendants_count - 1));
    }
    return InlineCursor();
  }
  NOTREACHED();
}

InlineCursor InlineCursor::CursorForMovingAcrossFragmentainer() const {
  DCHECK(IsNotNull());
  if (IsBlockFragmented()) {
    return *this;
  }
  InlineCursor cursor(*GetLayoutBlockFlow());
  const auto& item = *CurrentItem();
  while (cursor && !cursor.TryMoveTo(item)) {
    cursor.MoveToNextFragmentainer();
  }
  DCHECK(cursor) << *this;
  return cursor;
}

void InlineCursor::ExpandRootToContainingBlock() {
  if (fragment_items_) {
    const unsigned index_diff = base::checked_cast<unsigned>(
        items_.data() - fragment_items_->Items().data());
    DCHECK_LT(index_diff, fragment_items_->Items().size());
    const unsigned item_index = ToSpanIndex(current_.item_iter_);
    items_ = fragment_items_->Items();
    // Update the iterator to the one for the new span.
    MoveToItem(items_.begin() + item_index + index_diff);
    return;
  }
  NOTREACHED();
}

bool InlineCursorPosition::HasSoftWrapToNextLine() const {
  DCHECK(IsLineBox());
  const InlineBreakToken* break_token = GetInlineBreakToken();
  return break_token && !break_token->IsForcedBreak();
}

bool InlineCursorPosition::IsInlineLeaf() const {
  if (IsHiddenDueToLayout()) {
    return false;
  }
  if (IsText()) {
    return !IsLayoutGeneratedText();
  }
  if (IsAtomicInline()) {
    return !IsListMarker();
  }
  return false;
}

bool InlineCursorPosition::IsPartOfCulledInlineBox(
    const LayoutInline& layout_inline) const {
  DCHECK(!layout_inline.ShouldCreateBoxFragment());
  DCHECK(*this);
  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  if (layout_object->IsAtomicInline()) {
    return false;
  }
  // We use |IsInline()| to exclude floating and out-of-flow objects.
  // When |Current()| is block-in-inline, e.g. <span><div>foo</div></span>, it
  // should be part of culled inline box[1].
  // [1]
  // external/wpt/shadow-dom/DocumentOrShadowRoot-prototype-elementFromPoint.html
  if (!layout_object->IsInline() && !layout_object->IsBlockInInline()) {
    return false;
  }
  DCHECK(!layout_object->IsFloatingOrOutOfFlowPositioned());
  DCHECK(!BoxFragment() || !BoxFragment()->IsFormattingContextRoot());
  for (const LayoutObject* parent = layout_object->Parent(); parent;
       parent = parent->Parent()) {
    // Children of culled inline should be included.
    if (parent == &layout_inline) {
      return true;
    }
    // Grand children should be included only if children are also culled.
    if (const auto* parent_layout_inline = DynamicTo<LayoutInline>(parent)) {
      if (!parent_layout_inline->ShouldCreateBoxFragment()) {
        continue;
      }
    }
    return false;
  }
  return false;
}

bool InlineCursor::IsLastLineInInlineBlock() const {
  DCHECK(Current().IsLineBox());
  if (!GetLayoutBlockFlow()->IsInline()) {
    return false;
  }
  InlineCursor next_sibling(*this);
  for (;;) {
    next_sibling.MoveToNextSkippingChildren();
    if (!next_sibling) {
      return true;
    }
    if (next_sibling.Current().IsLineBox()) {
      return false;
    }
    // There maybe other top-level objects such as floats, OOF, or list-markers.
  }
}

bool InlineCursor::IsBeforeSoftLineBreak() const {
  if (Current().IsLineBreak()) {
    return false;
  }
  // Inline block is not be container line box.
  // See paint/selection/text-selection-inline-block.html.
  InlineCursor line(*this);
  line.MoveToContainingLine();
  if (line.IsLastLineInInlineBlock()) {
    // We don't paint a line break the end of inline-block
    // because if an inline-block is at the middle of line, we should not paint
    // a line break.
    // Old layout paints line break if the inline-block is at the end of line,
    // but since its complex to determine if the inline-block is at the end of
    // line on NG, we just cancels block-end line break painting for any
    // inline-block.
    return false;
  }
  InlineCursor last_leaf(line);
  last_leaf.MoveToLastLogicalLeaf();
  if (last_leaf != *this) {
    return false;
  }
  // Even If |fragment| is before linebreak, if its direction differs to line
  // direction, we don't paint line break. See
  // paint/selection/text-selection-newline-mixed-ltr-rtl.html.
  return line.Current().BaseDirection() == Current().ResolvedDirection();
}

bool InlineCursorPosition::CanHaveChildren() const {
  if (item_) {
    return item_->Type() == FragmentItem::kLine ||
           (item_->Type() == FragmentItem::kBox && !item_->IsAtomicInline());
  }
  NOTREACHED();
}

TextDirection InlineCursorPosition::BaseDirection() const {
  DCHECK(IsLineBox());
  if (item_) {
    return item_->BaseDirection();
  }
  NOTREACHED();
}

UBiDiLevel InlineCursorPosition::BidiLevel() const {
  if (IsText()) {
    if (IsLayoutGeneratedText()) {
      // TODO(yosin): Until we have clients, we don't support bidi-level for
      // ellipsis and soft hyphens. crbug.com/1423660
      return 0;
    }
    const auto& layout_text = *To<LayoutText>(GetLayoutObject());
    DCHECK(!layout_text.NeedsLayout()) << this;
    const auto [items, check_layout_object] = InlineItemsFor(layout_text);
    if (!items || items->empty()) {
      // In case of <br>, <wbr>, text-combine-upright, etc.
      return 0;
    }
    const TextOffsetRange offset = TextOffset();
    for (size_t index = 0; index < items->size(); ++index) {
      const InlineItem& item = *(*items)[index];
      if (check_layout_object && item.GetLayoutObject() != &layout_text)
          [[unlikely]] {
        continue;
      }
      if (item.StartOffset() <= offset.start &&
          item.EndOffset() >= offset.end) {
        return item.BidiLevel();
      }
    }
    NOTREACHED() << this;
  }

  if (IsAtomicInline()) {
    DCHECK(GetLayoutObject()->FragmentItemsContainer());
    const LayoutBlockFlow& block_flow =
        *GetLayoutObject()->FragmentItemsContainer();
    const InlineItems& items = block_flow.GetInlineNodeData()->items;
    for (size_t index = 0; index < items.size(); ++index) {
      const InlineItem& item = *items[index];
      if (item.GetLayoutObject() == GetLayoutObject()) {
        return item.BidiLevel();
      }
    }
    NOTREACHED() << this;
  }

  NOTREACHED();
}

std::pair<const InlineItems*, bool> InlineCursorPosition::InlineItemsFor(
    const LayoutText& layout_text) const {
  // Blink reads the text's own span of items here, and the block's first-line
  // items for a first-line style. The Runtime's texts have no span of their
  // own, and the block's lines have no first-line items yet, so this reads the
  // block's items and keeps those of the text, as Blink does with first-line
  // items. Blink gives a <br> no span of items, so its level is 0.
  if (layout_text.IsBR()) [[unlikely]] {
    return {nullptr, false};
  }
  if (const LayoutBlockFlow* block_flow =
          layout_text.FragmentItemsContainer()) {
    if (const InlineNodeData* node_data = block_flow->GetInlineNodeData()) {
      return {&node_data->items, true};
    }
  }
  return {nullptr, false};
}

const Node* InlineCursorPosition::GetNode() const {
  if (const LayoutObject* layout_object = GetLayoutObject()) {
    return layout_object->GetNode();
  }
  return nullptr;
}

std::u16string_view InlineCursorPosition::Text(
    const InlineCursor& cursor) const {
  DCHECK(IsText());
  cursor.CheckValid(*this);
  if (item_) {
    return item_->Text(cursor.Items());
  }
  NOTREACHED();
}

PhysicalRect InlineCursor::CurrentLocalRect(unsigned start_offset,
                                            unsigned end_offset) const {
  DCHECK(Current().IsText());
  if (current_.item_) {
    return current_.item_->LocalRect(current_.item_->Text(*fragment_items_),
                                     start_offset, end_offset);
  }
  NOTREACHED();
}

PhysicalRect InlineCursor::CurrentRectInFirstContainerFragment() const {
  PhysicalRect rect = Current().RectInContainerFragment();
  if (ContainerFragment().IsFirstForNode()) {
    return rect;
  }
  const PhysicalBoxFragment& first_container_fragment =
      *To<LayoutBox>(ContainerFragment().GetSelfOrContainerLayoutObject())
           ->GetPhysicalFragment(0);
  rect.offset += ContainerFragment().OffsetFromRootFragmentationContext() -
                 first_container_fragment.OffsetFromRootFragmentationContext();
  return rect;
}

LayoutUnit InlineCursor::CaretInlinePositionForOffset(unsigned offset) const {
  DCHECK(Current().IsText());
  if (current_.item_) {
    return current_.item_->CaretInlinePositionForOffset(
        current_.item_->Text(*fragment_items_), offset);
  }
  NOTREACHED();
}

LogicalRect InlineCursorPosition::ConvertChildToLogical(
    const PhysicalRect& physical_rect) const {
  return WritingModeConverter(
             {Style().GetWritingMode(), ResolvedOrBaseDirection()}, Size())
      .ToLogical(physical_rect);
}

PhysicalRect InlineCursorPosition::ConvertChildToPhysical(
    const LogicalRect& logical_rect) const {
  return WritingModeConverter(
             {Style().GetWritingMode(), ResolvedOrBaseDirection()}, Size())
      .ToPhysical(logical_rect);
}

uint32_t InlineCursor::SpanBeginItemIndex() const {
  DCHECK(HasRoot());
  DCHECK(!items_.empty());
  DCHECK(fragment_items_->IsSubSpan(items_));
  const uint32_t delta = base::checked_cast<uint32_t>(
      items_.data() - fragment_items_->Items().data());
  DCHECK_LT(delta, fragment_items_->Items().size());
  return delta;
}

void InlineCursor::MoveTo(const InlineCursorPosition& position) {
  CheckValid(position);
  current_ = position;
}

void InlineCursor::MoveToItem(const ItemsSpan::iterator& iter) {
  DCHECK(HasRoot());
  DCHECK(iter >= items_.begin() && iter <= items_.end());
  if (iter != items_.end()) {
    current_.Set(iter);
    return;
  }
  MakeNull();
}

void InlineCursor::MoveTo(const FragmentItem& fragment_item) {
  if (TryMoveTo(fragment_item)) {
    return;
  }
  NOTREACHED() << *this << " " << fragment_item;
}

bool InlineCursor::TryMoveTo(const FragmentItem& fragment_item) {
  DCHECK(HasRoot());
  // Note: We use address instead of iterator because we can't compare
  // iterators in different span. See |base::CheckedContiguousIterator<T>|.
  const ptrdiff_t index = &fragment_item - items_.data();
  if (index < 0 || static_cast<size_t>(index) >= items_.size()) {
    return false;
  }
  MoveToItem(items_.begin() + index);
  return true;
}

void InlineCursor::MoveTo(const InlineCursor& cursor) {
  if (cursor.current_.item_) {
    if (!fragment_items_) {
      SetRoot(*cursor.root_box_fragment_, *cursor.fragment_items_);
    }
    return MoveTo(*cursor.current_.item_);
  }
  *this = cursor;
}

void InlineCursor::MoveToParent() {
  uint32_t count = 0;
  if (!Current()) [[unlikely]] {
    return;
  }
  for (;;) {
    MoveToPrevious();
    if (!Current()) {
      return;
    }
    ++count;
    if (Current()->DescendantsCount() > count) {
      return;
    }
  }
}

void InlineCursor::MoveToContainingLine() {
  DCHECK(!Current().IsLineBox());
  if (current_.item_) {
    while (current_.item_ && !Current().IsLineBox()) {
      MoveToPrevious();
    }
    return;
  }
  NOTREACHED();
}

bool InlineCursor::IsAtFirst() const {
  if (const FragmentItem* item = Current().Item()) {
    return item == &items_.front();
  }
  return false;
}

void InlineCursor::MoveToFirst() {
  if (HasRoot()) {
    MoveToItem(items_.begin());
    return;
  }
  NOTREACHED();
}

void InlineCursor::MoveToFirstChild() {
  DCHECK(Current().CanHaveChildren());
  if (!TryMoveToFirstChild()) {
    MakeNull();
  }
}

void InlineCursor::MoveToFirstLine() {
  if (HasRoot()) {
    auto iter = std::find_if(items_.begin(), items_.end(),
                             [](const FragmentItem& item) {
                               return item.Type() == FragmentItem::kLine;
                             });
    if (iter != items_.end()) {
      MoveToItem(iter);
      return;
    }
    MakeNull();
    return;
  }
  NOTREACHED();
}

void InlineCursor::MoveToFirstLogicalLeaf() {
  DCHECK(Current().IsLineBox());
  // TODO(yosin): This isn't correct for mixed Bidi. Fix it. Besides, we
  // should compute and store it during layout.
  // TODO(yosin): We should check direction of each container instead of line
  // box.
  if (IsLtr(Current().Style().Direction())) {
    while (TryMoveToFirstChild()) {
      continue;
    }
    return;
  }
  while (TryMoveToLastChild()) {
    continue;
  }
}

void InlineCursor::MoveToFirstNonPseudoLeaf() {
  for (InlineCursor cursor = *this; cursor; cursor.MoveToNext()) {
    if (cursor.Current().IsLineBox()) {
      continue;
    }
    if (cursor.Current()->IsBlockInInline()) {
      if (cursor.Current()->BlockInInline().NonPseudoNode()) {
        *this = cursor;
        return;
      }
      continue;
    }
    if (!cursor.Current().GetLayoutObject()->NonPseudoNode()) {
      continue;
    }
    if (cursor.Current().IsText()) {
      if (cursor.Current().IsLayoutGeneratedText()) {
        continue;
      }
      DCHECK(!cursor.Current().IsLayoutGeneratedText()) << cursor;
      if (cursor.Current().IsLineBreak()) {
        // We ignore line break character, e.g. newline with white-space:pre,
        // like |MoveToLastNonPseudoLeaf()| as consistency.
        // See |ParameterizedVisibleUnitsLineTest.EndOfLineWithWhiteSpacePre|
        auto next = cursor;
        next.MoveToNext();
        if (next) {
          continue;
        }
      }
      *this = cursor;
      return;
    }
    if (cursor.Current().IsInlineLeaf()) {
      *this = cursor;
      return;
    }
  }
  MakeNull();
}

void InlineCursor::MoveToLastChild() {
  DCHECK(Current().CanHaveChildren());
  if (!TryMoveToLastChild()) {
    MakeNull();
  }
}

void InlineCursor::MoveToLastLine() {
  DCHECK(HasRoot());
  auto iter = std::find_if(items_.rbegin(), items_.rend(),
                           [](const FragmentItem& item) {
                             return item.Type() == FragmentItem::kLine;
                           });
  if (iter != items_.rend()) {
    MoveToItem(std::next(iter).base());
  } else {
    MakeNull();
  }
}

void InlineCursor::MoveToLastLogicalLeaf() {
  DCHECK(Current().IsLineBox());
  // TODO(yosin): This isn't correct for mixed Bidi. Fix it. Besides, we
  // should compute and store it during layout.
  // TODO(yosin): We should check direction of each container instead of line
  // box.
  if (IsLtr(Current().Style().Direction())) {
    while (TryMoveToLastChild()) {
      continue;
    }
    return;
  }
  while (TryMoveToFirstChild()) {
    continue;
  }
}

void InlineCursor::MoveToLastNonPseudoLeaf() {
  // TODO(yosin): We should introduce |IsTruncated()| to avoid to use
  // |is_hidden_due_to_layout|. See also |LayoutText::GetTextBoxInfo()|.
  // When "text-overflow:ellipsis" specified, items usually are:
  //  [i+0] original non-truncated text (IsHiddenDueToLayout()=true)
  //  [i+1] truncated text
  //  [i+2] ellipsis (IsLayoutGeneratedText())
  // But this is also possible:
  //  [i+0] atomic inline box
  //  [i+1] ellipsis (IsLayoutGeneratedText())
  InlineCursor last_leaf;
  bool is_hidden_due_to_layout = false;
  for (InlineCursor cursor = *this; cursor; cursor.MoveToNext()) {
    if (cursor.Current().IsLineBox()) {
      continue;
    }
    if (cursor.Current()->IsBlockInInline()) {
      if (cursor.Current()->BlockInInline().NonPseudoNode()) {
        last_leaf = cursor;
      }
      continue;
    }
    if (!cursor.Current().GetLayoutObject()->NonPseudoNode()) {
      continue;
    }
    if (cursor.Current().IsLineBreak() && last_leaf) {
      break;
    }
    if (cursor.Current().IsText()) {
      if (cursor.Current().IsLayoutGeneratedText()) {
        // |cursor| is at ellipsis.
        break;
      }
      if (is_hidden_due_to_layout && !cursor.Current().IsHiddenDueToLayout()) {
        // |cursor| is at truncated text.
        break;
      }
      is_hidden_due_to_layout = cursor.Current().IsHiddenDueToLayout();
      // Exclude bidi control only fragment, e.g.
      // <p dir=ltr>&#x202B;xyz ABC.&#x202C;</p> has
      //  [0] "\u202Bxyz "
      //  [1] "ABC"
      //  [2] "."
      //  [3] "\u202C"
      // See "editing/selection/home-end.html"
      if (IsBidiControl(cursor.Current().Text(cursor))) {
        continue;
      }
      last_leaf = cursor;
      continue;
    }
    if (cursor.Current().IsInlineLeaf()) {
      last_leaf = cursor;
    }
  }
  *this = last_leaf;
}

void InlineCursor::MoveToNextInlineLeaf() {
  if (Current() && Current().IsInlineLeaf()) {
    MoveToNext();
  }
  while (Current() && !Current().IsInlineLeaf()) {
    MoveToNext();
  }
}

void InlineCursor::MoveToNextInlineLeafIgnoringLineBreak() {
  do {
    MoveToNextInlineLeaf();
  } while (Current() && Current().IsLineBreak());
}

void InlineCursor::MoveToNextInlineLeafOnLine() {
  MoveToLastForSameLayoutObject();
  if (IsNull()) {
    return;
  }
  InlineCursor last_item = *this;
  MoveToContainingLine();
  InlineCursor cursor = CursorForDescendants();
  cursor.MoveTo(last_item);
  // Note: AX requires this for AccessibilityLayoutTest.NextOnLine.
  // If the cursor is on a container, move to the next content
  // not within the container.
  if (cursor.Current().IsInlineLeaf()) {
    cursor.MoveToNextInlineLeaf();
  } else {
    // Skip over descendants.
    cursor.MoveToNextSkippingChildren();  // Skip over descendants.
    // Ensure that a leaf is returned.
    if (cursor.Current() && !cursor.Current().IsInlineLeaf()) {
      cursor.MoveToNextInlineLeaf();
    }
  }
  MoveTo(cursor);
  DCHECK(!cursor.Current() || cursor.Current().IsInlineLeaf())
      << "Must return an empty or inline leaf position, returned: "
      << cursor.Current().GetLayoutObject();
}

void InlineCursor::MoveToNextLine() {
  DCHECK(Current().IsLineBox());
  if (current_.item_) {
    do {
      MoveToNextSkippingChildren();
    } while (Current() && !Current().IsLineBox());
    return;
  }
  NOTREACHED();
}

void InlineCursor::MoveToNextLineIncludingFragmentainer() {
  MoveToNextLine();
  if (!Current() && max_fragment_index_ && CanMoveAcrossFragmentainer()) {
    MoveToNextFragmentainer();
    if (Current() && !Current().IsLineBox()) {
      MoveToFirstLine();
    }
  }
}

void InlineCursor::MoveToPreviousInlineLeaf() {
  if (Current() && Current().IsInlineLeaf()) {
    MoveToPrevious();
  }
  while (Current() && !Current().IsInlineLeaf()) {
    MoveToPrevious();
  }
}

void InlineCursor::MoveToPreviousInlineLeafIgnoringLineBreak() {
  do {
    MoveToPreviousInlineLeaf();
  } while (Current() && Current().IsLineBreak());
}

void InlineCursor::MoveToPreviousInlineLeafOnLine() {
  if (IsNull()) {
    return;
  }
  InlineCursor first_item = *this;
  MoveToContainingLine();
  InlineCursor cursor = CursorForDescendants();
  cursor.MoveTo(first_item);
  cursor.MoveToPreviousInlineLeaf();
  MoveTo(cursor);
}

void InlineCursor::MoveToPreviousLine() {
  // Note: List marker is sibling of line box.
  DCHECK(Current().IsLineBox());
  if (current_.item_) {
    do {
      MoveToPrevious();
    } while (Current() && !Current().IsLineBox());
    return;
  }
  NOTREACHED();
}

bool InlineCursor::TryMoveToFirstChild() {
  if (!Current().HasChildren()) {
    return false;
  }
  MoveToItem(current_.item_iter_ + 1);
  return true;
}

bool InlineCursor::TryMoveToLastChild() {
  if (!Current().HasChildren()) {
    return false;
  }
  const auto end = current_.item_iter_ + CurrentItem()->DescendantsCount();
  MoveToNext();  // Move to the first child.
  DCHECK(!IsNull());
  while (true) {
    ItemsSpan::iterator previous = Current().item_iter_;
    DCHECK(previous < end);
    MoveToNextSkippingChildren();
    if (!Current() || Current().item_iter_ == end) {
      MoveToItem(previous);
      break;
    }
  }
  return true;
}

void InlineCursor::MoveToNext() {
  DCHECK(HasRoot());
  if (!current_.item_) [[unlikely]] {
    return;
  }
  // Expensive DCHECK as MoveToNext() is called frequently.
  DCHECK(current_.item_iter_ != items_.end());
  if (++current_.item_iter_ != items_.end()) {
    current_.item_ = &*current_.item_iter_;
    return;
  }
  MakeNull();
}

void InlineCursor::MoveToNextSkippingChildren() {
  DCHECK(HasRoot());
  if (!current_.item_) [[unlikely]] {
    return;
  }
  // If the current item has |DescendantsCount|, add it to move to the next
  // sibling, skipping all children and their descendants.
  if (uint32_t descendants_count = current_.item_->DescendantsCount()) {
    return MoveToItem(current_.item_iter_ + descendants_count);
  }
  return MoveToNext();
}

void InlineCursor::MoveToPrevious() {
  DCHECK(HasRoot());
  if (!current_.item_) [[unlikely]] {
    return;
  }
  if (current_.item_iter_ == items_.begin()) {
    return MakeNull();
  }
  --current_.item_iter_;
  current_.item_ = &*current_.item_iter_;
}

void InlineCursor::MoveToPreviousFragmentainer() {
  DCHECK(CanMoveAcrossFragmentainer());
  if (fragment_index_) {
    DecrementFragmentIndex();
    if (TrySetRootFragmentItems()) {
      MoveToItem(items_.end() - 1);
      return;
    }
  }
  MakeNull();
}

void InlineCursor::MoveToPreviousIncludingFragmentainer() {
  MoveToPrevious();
  if (!Current() && max_fragment_index_ && CanMoveAcrossFragmentainer()) {
    MoveToPreviousFragmentainer();
  }
}

void InlineCursor::MoveToFirstIncludingFragmentainer() {
  if (!fragment_index_) {
    MoveToFirst();
    return;
  }

  ResetFragmentIndex();
  if (!TrySetRootFragmentItems()) {
    MakeNull();
  }
}

void InlineCursor::MoveToNextFragmentainer() {
  DCHECK(CanMoveAcrossFragmentainer());
  if (fragment_index_ < max_fragment_index_) {
    IncrementFragmentIndex();
    if (TrySetRootFragmentItems()) {
      return;
    }
  }
  MakeNull();
}

void InlineCursor::MoveToNextIncludingFragmentainer() {
  MoveToNext();
  if (!Current() && max_fragment_index_ && CanMoveAcrossFragmentainer()) {
    MoveToNextFragmentainer();
  }
}

void InlineCursor::SlowMoveToForIfNeeded(const LayoutObject& layout_object) {
  while (Current() && Current().GetLayoutObject() != &layout_object) {
    MoveToNextIncludingFragmentainer();
  }
}

void InlineCursor::SlowMoveToFirstFor(const LayoutObject& layout_object) {
  MoveToFirstIncludingFragmentainer();
  SlowMoveToForIfNeeded(layout_object);
}

void InlineCursor::SlowMoveToNextForSameLayoutObject(
    const LayoutObject& layout_object) {
  MoveToNextIncludingFragmentainer();
  SlowMoveToForIfNeeded(layout_object);
}

void InlineCursor::MoveTo(const LayoutObject& layout_object) {
  DCHECK(layout_object.IsInInlineFormattingContext());
  if (layout_object.IsOutOfFlowPositioned()) [[unlikely]] {
    MakeNull();
    return;
  }

  // If this cursor is rootless, find the root of the inline formatting context.
  bool is_descendants_cursor = false;
  if (!HasRoot()) {
    const LayoutBlockFlow* root = layout_object.FragmentItemsContainer();
    DCHECK(root);
    SetRoot(*root);
    if (!HasRoot()) [[unlikely]] {
      MakeNull();
      return;
    }
    DCHECK(!IsDescendantsCursor());
  } else {
    is_descendants_cursor = IsDescendantsCursor();
  }

  uint32_t item_index = layout_object.FirstInlineFragmentItemIndex();
  if (!item_index) [[unlikely]] {
#if EXPENSIVE_DCHECKS_ARE_ON()
    const LayoutBlockFlow* root = layout_object.FragmentItemsContainer();
    InlineCursor check_cursor(*root);
    check_cursor.SlowMoveToFirstFor(layout_object);
    DCHECK(!check_cursor);
#endif
    MakeNull();
    return;
  }
  // |FirstInlineFragmentItemIndex| is 1-based. Convert to 0-based index.
  DCHECK_GT(item_index, 0UL);
  --item_index;

  // Find |FragmentItems| that contains |item_index|.
  DCHECK_EQ(is_descendants_cursor, IsDescendantsCursor());
  if (root_block_flow_) {
    DCHECK(!is_descendants_cursor);
    while (item_index >= fragment_items_->EndItemIndex()) {
      MoveToNextFragmentainer();
      if (!Current()) {
        return;
      }
    }
    DCHECK_GE(item_index, fragment_items_->SizeOfEarlierFragments());
    item_index -= fragment_items_->SizeOfEarlierFragments();
#if EXPENSIVE_DCHECKS_ARE_ON()
    InlineCursor check_cursor(*root_block_flow_);
    check_cursor.SlowMoveToFirstFor(layout_object);
    DCHECK_EQ(check_cursor.Current().Item(),
              &fragment_items_->Items()[item_index]);
#endif
  } else {
    // If |this| is not rooted at |LayoutBlockFlow|, iterate |FragmentItems|
    // from |LayoutBlockFlow|.
    if (fragment_items_->HasItemIndex(item_index)) {
      DCHECK_GE(item_index, fragment_items_->SizeOfEarlierFragments());
      item_index -= fragment_items_->SizeOfEarlierFragments();
    } else {
      InlineCursor cursor;
      for (cursor.MoveTo(layout_object);;
           cursor.MoveToNextForSameLayoutObject()) {
        if (!cursor || cursor.fragment_items_->SizeOfEarlierFragments() >
                           fragment_items_->SizeOfEarlierFragments()) {
          MakeNull();
          return;
        }
        if (cursor.fragment_items_ == fragment_items_) {
          DCHECK_GE(cursor.Current().Item(), fragment_items_->Items().data());
          item_index = base::checked_cast<uint32_t>(
              cursor.Current().Item() - fragment_items_->Items().data());
          break;
        }
      }
    }
#if EXPENSIVE_DCHECKS_ARE_ON()
    const LayoutBlockFlow* root = layout_object.FragmentItemsContainer();
    InlineCursor check_cursor(*root);
    check_cursor.SlowMoveToFirstFor(layout_object);
    while (check_cursor && fragment_items_ != check_cursor.fragment_items_) {
      check_cursor.SlowMoveToNextForSameLayoutObject(layout_object);
    }
    DCHECK_EQ(check_cursor.Current().Item(),
              &fragment_items_->Items()[item_index]);
#endif

    // Skip items before |items_|, in case |this| is part of IFC.
    if (is_descendants_cursor) [[unlikely]] {
      const uint32_t span_begin_item_index = SpanBeginItemIndex();
      while (item_index < span_begin_item_index) [[unlikely]] {
        const FragmentItem& item = fragment_items_->Items()[item_index];
        const uint32_t next_delta = item.DeltaToNextForSameLayoutObject();
        if (!next_delta) {
          MakeNull();
          return;
        }
        item_index += next_delta;
      }
      if (item_index >= span_begin_item_index + items_.size()) [[unlikely]] {
        MakeNull();
        return;
      }
      DCHECK_GE(item_index, span_begin_item_index);
      item_index -= span_begin_item_index;
    }
  }

  DCHECK_LT(item_index, items_.size());
  current_.Set(items_.begin() + item_index);
}

void InlineCursor::MoveToNextForSameLayoutObjectExceptCulledInline() {
  if (!Current()) {
    return;
  }
  if (uint32_t delta = current_.item_->DeltaToNextForSameLayoutObject()) {
    while (true) {
      // Return if the next index is in the current range.
      const uint32_t delta_to_end =
          base::checked_cast<uint32_t>(items_.end() - current_.item_iter_);
      if (delta < delta_to_end) {
        MoveToItem(current_.item_iter_ + delta);
        return;
      }

      // |this| is |IsDescendantsCursor| and the next item is out of the
      // specified range, or the next item is in following fragmentainers.
      if (!CanMoveAcrossFragmentainer()) {
        break;
      }

      MoveToNextFragmentainer();
      if (!Current()) {
        NOTREACHED();
      }
      DCHECK_GE(delta, delta_to_end);
      delta -= delta_to_end;
    }
  }
  MakeNull();
}

void InlineCursor::MoveToLastForSameLayoutObject() {
  if (!Current()) {
    return;
  }
  InlineCursorPosition last;
  do {
    last = Current();
    MoveToNextForSameLayoutObject();
  } while (Current());
  MoveTo(last);
}

//
// Functions to enumerate fragments that contribute to a culled inline.
//

// Traverse the |LayoutObject| tree in pre-order DFS and find a |LayoutObject|
// that contributes to the culled inline.
const LayoutObject* InlineCursor::CulledInlineTraversal::Find(
    const LayoutObject* child) const {
  while (child) {
    if (child->IsText()) {
      return child;
    }

    if (child->IsBox()) {
      if (!child->IsFloatingOrOutOfFlowPositioned() &&
          // Some objects are out of the IFC although they look like in-flow
          // (`!IsFloatingOrOutOfFlowPositioned()`), such as ruby annotations or
          // after block-in-inline splits.
          child->IsInInlineFormattingContext()) {
        return child;
      }
      child = child->NextInPreOrderAfterChildren(layout_inline_);
      continue;
    }

    if (const auto* child_layout_inline = DynamicTo<LayoutInline>(child)) {
      if (child_layout_inline->ShouldCreateBoxFragment()) {
        return child;
      }

      // A culled inline can be computed from its direct children, but when the
      // child is also culled, traverse its grand children.
      if (const LayoutObject* grand_child = child_layout_inline->FirstChild()) {
        child = grand_child;
        continue;
      }
    }

    child = child->NextInPreOrderAfterChildren(layout_inline_);
  }
  return nullptr;
}

void InlineCursor::CulledInlineTraversal::SetUseFragmentTree(
    const LayoutInline& layout_inline) {
  layout_inline_ = &layout_inline;
  use_fragment_tree_ = true;
}

const LayoutObject* InlineCursor::CulledInlineTraversal::MoveToFirstFor(
    const LayoutInline& layout_inline) {
  layout_inline_ = &layout_inline;
  use_fragment_tree_ = false;
  current_object_ = Find(layout_inline.FirstChild());
  return current_object_;
}

const LayoutObject* InlineCursor::CulledInlineTraversal::MoveToNext() {
  if (!current_object_) {
    return nullptr;
  }
  current_object_ =
      Find(current_object_->NextInPreOrderAfterChildren(layout_inline_));
  return current_object_;
}

void InlineCursor::MoveToFirstForCulledInline(
    const LayoutInline& layout_inline) {
  // When |this| is a descendant cursor, |this| may be limited to a very small
  // subset of the |LayoutObject| descendants, and that traversing
  // |LayoutObject| descendants is much more expensive. Prefer checking every
  // fragment in that case.
  if (IsDescendantsCursor()) {
    culled_inline_.SetUseFragmentTree(layout_inline);
    DCHECK(!CanMoveAcrossFragmentainer());
    MoveToFirst();
    while (Current() && !Current().IsPartOfCulledInlineBox(layout_inline)) {
      MoveToNext();
    }
    return;
  }

  if (const LayoutObject* layout_object =
          culled_inline_.MoveToFirstFor(layout_inline)) {
    MoveTo(*layout_object);
    // This |MoveTo| may fail if |this| is a descendant cursor. Try the next
    // |LayoutObject|.
    MoveToNextCulledInlineDescendantIfNeeded();
  }
}

void InlineCursor::MoveToNextForCulledInline() {
  DCHECK(culled_inline_);
  if (culled_inline_.UseFragmentTree()) {
    const LayoutInline* layout_inline = culled_inline_.GetLayoutInline();
    DCHECK(layout_inline);
    DCHECK(!CanMoveAcrossFragmentainer());
    do {
      MoveToNext();
    } while (Current() && !Current().IsPartOfCulledInlineBox(*layout_inline));
    return;
  }

  MoveToNextForSameLayoutObjectExceptCulledInline();
  // If we're at the end of fragments for the current |LayoutObject| that
  // contributes to the current culled inline, find the next |LayoutObject|.
  MoveToNextCulledInlineDescendantIfNeeded();
}

void InlineCursor::MoveToNextCulledInlineDescendantIfNeeded() {
  DCHECK(culled_inline_);
  if (Current()) {
    return;
  }

  while (const LayoutObject* layout_object = culled_inline_.MoveToNext()) {
    MoveTo(*layout_object);
    if (Current()) {
      return;
    }
  }
}

void InlineCursor::ResetFragmentIndex() {
  fragment_index_ = 0;
  previously_consumed_block_size_ = LayoutUnit();
}

void InlineCursor::DecrementFragmentIndex() {
  DCHECK(fragment_index_);
  --fragment_index_;
  previously_consumed_block_size_ = LayoutUnit();
  if (!fragment_index_) {
    return;
  }
  // Note: |LayoutBox::GetPhysicalFragment(wtf_size_t)| is O(1).
  const auto& root_box_fragment =
      *root_block_flow_->GetPhysicalFragment(fragment_index_ - 1);
  if (const BlockBreakToken* break_token = root_box_fragment.GetBreakToken()) {
    previously_consumed_block_size_ = break_token->ConsumedBlockSize();
  }
}

void InlineCursor::IncrementFragmentIndex() {
  DCHECK_LE(fragment_index_, max_fragment_index_);
  fragment_index_++;
  if (!root_box_fragment_) {
    return;
  }
  if (const BlockBreakToken* break_token =
          root_box_fragment_->GetBreakToken()) {
    previously_consumed_block_size_ = break_token->ConsumedBlockSize();
  }
}

void InlineCursor::MoveToIncludingCulledInline(
    const LayoutObject& layout_object) {
  DCHECK(layout_object.IsInInlineFormattingContext());

  culled_inline_.Reset();
  MoveTo(layout_object);
  if (Current() || !HasRoot()) {
    return;
  }

  // If this is a culled inline, find fragments for descendant |LayoutObject|s
  // that contribute to the culled inline.
  if (const auto* layout_inline = DynamicTo<LayoutInline>(layout_object)) {
    if (!layout_inline->ShouldCreateBoxFragment()) {
      MoveToFirstForCulledInline(*layout_inline);
    }
  }
}

void InlineCursor::MoveToNextForSameLayoutObject() {
  if (culled_inline_) [[unlikely]] {
    MoveToNextForCulledInline();
    return;
  }
  MoveToNextForSameLayoutObjectExceptCulledInline();
}

void InlineCursor::MoveToVisualLastForSameLayoutObject() {
  if (culled_inline_) {
    MoveToVisualFirstOrLastForCulledInline(true);
  } else {
    MoveToLastForSameLayoutObject();
  }
}

void InlineCursor::MoveToVisualFirstForSameLayoutObject() {
  if (culled_inline_) {
    MoveToVisualFirstOrLastForCulledInline(false);
  }
}

void InlineCursor::MoveToVisualFirstOrLastForCulledInline(bool last) {
  InlineCursorPosition found_position;
  std::optional<size_t> found_index;
  uint32_t found_fragment_index = 0;

  // Iterate through the remaining fragments to find the lowest/greatest index.
  for (; Current(); MoveToNextForSameLayoutObject()) {
    // Index of the current fragment into |fragment_items_|.
    size_t index = Current().Item() - fragment_items_->Items().data();
    DCHECK_LT(index, fragment_items_->Size());
    if (!found_index || (last && index > *found_index) ||
        (!last && index < *found_index)) {
      found_position = Current();
      found_index = index;
      found_fragment_index = fragment_index_;

      // Break if there cannot be any fragment lower/greater than this one.
      if ((last && index == fragment_items_->Size() - 1) ||
          (!last && index == 0)) {
        break;
      }
    }
  }

  DCHECK(found_position);
  if (fragment_index_ > found_fragment_index) {
    while (fragment_index_ > found_fragment_index) {
      DecrementFragmentIndex();
    }
    CHECK(TrySetRootFragmentItems());
  }
  MoveTo(found_position);
}

//
// |InlineBackwardCursor| functions.
//
InlineBackwardCursor::InlineBackwardCursor(const InlineCursor& cursor)
    : cursor_(cursor) {
  if (cursor.HasRoot()) {
    DCHECK(!cursor || cursor.items_.begin() == cursor.Current().item_iter_);
    for (InlineCursor sibling(cursor); sibling;
         sibling.MoveToNextSkippingChildren()) {
      sibling_item_iterators_.push_back(sibling.Current().item_iter_);
    }
    current_index_ =
        base::checked_cast<uint32_t>(sibling_item_iterators_.size());
    if (current_index_) {
      current_.Set(sibling_item_iterators_[--current_index_]);
    }
    return;
  }
  DCHECK(!cursor);
}

InlineBackwardCursor::~InlineBackwardCursor() = default;

InlineCursor InlineBackwardCursor::CursorForDescendants() const {
  if (current_.item_) {
    InlineCursor cursor(cursor_);
    cursor.MoveToItem(sibling_item_iterators_[current_index_]);
    return cursor.CursorForDescendants();
  }
  NOTREACHED();
}

void InlineBackwardCursor::MoveToPreviousSibling() {
  if (current_index_) {
    if (current_.item_) {
      current_.Set(sibling_item_iterators_[--current_index_]);
      return;
    }
    NOTREACHED();
  }
  current_.Clear();
}

std::ostream& operator<<(std::ostream& ostream, const InlineCursor& cursor) {
  if (!cursor) {
    return ostream << "InlineCursor()";
  }
  DCHECK(cursor.HasRoot());
  return ostream << "InlineCursor(" << *cursor.CurrentItem() << ")";
}

std::ostream& operator<<(std::ostream& ostream, const InlineCursor* cursor) {
  if (!cursor) {
    return ostream << "<null>";
  }
  return ostream << *cursor;
}

#if DCHECK_IS_ON()
void InlineCursor::CheckValid(const InlineCursorPosition& position) const {
  if (position.Item()) {
    DCHECK(HasRoot());
    DCHECK_EQ(position.item_, &*position.item_iter_);
    const unsigned index = ToSpanIndex(position.item_iter_);
    DCHECK_LT(index, items_.size());
  }
}
#endif

}  // namespace mitto
