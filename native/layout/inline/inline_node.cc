// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_node.h"

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/line_box_fragment_builder.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

bool IsCollapsibleSpace(char16_t character) {
  return character == u' ' || character == u'\n' || character == u'\t' ||
         character == u'\r';
}

// Whether nothing is left of the text when its spaces have collapsed at the
// start of a block.
bool CollapsesToNothing(const LayoutText& text) {
  if (text.Text().empty()) {
    return true;
  }
  const WhiteSpaceCollapse collapse = text.Style().GetWhiteSpaceCollapse();
  if (ShouldPreserveWhiteSpaces(collapse)) {
    return false;
  }
  const bool preserves_breaks = ShouldPreserveBreaks(collapse);
  return std::ranges::all_of(text.Text(), [&](char16_t character) {
    return IsCollapsibleSpace(character) &&
           !(preserves_breaks && character == u'\n');
  });
}

}  // namespace

InlineNode::InlineNode(LayoutBlockFlow* block)
    : LayoutInputNode(block, kInline) {
  DCHECK(block);
  DCHECK(block->ChildrenInline());
}

const LayoutResult* InlineNode::Layout(
    const ConstraintSpace& space,
    const BreakToken* break_token,
    InlineChildLayoutContext* context) const {
  DCHECK(context);
  PrepareLayoutIfNeeded();
  // One line with nothing on it.
  GetLayoutBox()->View()->SetHasStandInLayout();

  LineBoxFragmentBuilder builder(*this, &Style(), space,
                                 space.GetWritingDirection(),
                                 To<InlineBreakToken>(break_token));
  builder.SetBaseDirection(Style().Direction());
  builder.SetIsSelfCollapsing();
  builder.SetIsEmptyLineBox();
  builder.SetBfcLineOffset(space.GetBfcOffset().line_offset);
  if (std::optional<LayoutUnit> forced_bfc_block_offset =
          space.ForcedBfcBlockOffset()) {
    builder.SetBfcBlockOffset(*forced_bfc_block_offset);
    builder.SetLineBoxBfcBlockOffset(*forced_bfc_block_offset);
  }
  builder.SetExclusionSpace(space.GetExclusionSpace());
  if (!builder.BfcBlockOffset()) {
    builder.SetAdjoiningObjectTypes(space.GetAdjoiningObjectTypes());
  }
  builder.SetLinesUntilClamp(space.LinesUntilClamp());
  builder.SetEndMarginStrut(space.GetMarginStrut());
  return builder.ToLineBoxFragment();
}

MinMaxSizesResult InlineNode::ComputeMinMaxSizes(
    WritingMode container_writing_mode,
    const ConstraintSpace& space,
    const MinMaxSizesInput& input) const {
  PrepareLayoutIfNeeded();
  return MinMaxSizesResult(MinMaxSizes(),
                           /*depends_on_block_constraints=*/false);
}

bool InlineNode::IsStickyImagesQuirkForContentSize() const {
  return GetDocument().InQuirksMode() &&
         Style().Display() == EDisplay::kTableCell &&
         Style().LogicalWidth().IsAuto();
}

bool InlineNode::HasFloats() const {
  for (const LayoutObject* child = GetLayoutBlockFlow()->FirstChild(); child;
       child = child->NextInPreOrder(GetLayoutBlockFlow())) {
    if (child->IsFloating()) {
      return true;
    }
  }
  return false;
}

bool InlineNode::IsBlockLevel() const {
  for (const LayoutObject* child = GetLayoutBlockFlow()->FirstChild(); child;
       child = child->NextSibling()) {
    if (child->IsFloatingOrOutOfFlowPositioned()) {
      continue;
    }
    // A break makes a line, whatever white space does.
    const LayoutText* text = DynamicTo<LayoutText>(child);
    if (!text || text->IsBR() || !CollapsesToNothing(*text)) {
      return false;
    }
  }
  return true;
}

void InlineNode::PrepareLayoutIfNeeded() const {
  // CollectInlines() takes the texts and the inline boxes as they are, so that
  // their marks go. One that stays would keep the next from the block.
  const LayoutBlockFlow* const block = GetLayoutBlockFlow();
  LayoutObject* child = block->FirstChild();
  while (child) {
    if (child->IsText() || child->IsLayoutInline()) {
      child->ClearNeedsLayout();
      child = child->NextInPreOrder(block);
    } else {
      child = child->NextInPreOrderAfterChildren(block);
    }
  }
}

}  // namespace mitto
