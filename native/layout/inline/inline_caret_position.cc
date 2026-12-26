// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_caret_position.cc
// Upstream: third_party/blink/renderer/core/layout/inline/offset_mapping.cc

#include "mitto/layout/inline/inline_caret_position.h"

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/bidi_adjustment.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/inline/text_offset_range.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/style/computed_style.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto {

namespace {

// The calculation takes the following input:
// - An inline formatting context as a |LayoutBlockFlow|
// - An offset in the |text_content| string of the above context
// - A TextAffinity
//
// The calculation iterates all inline fragments in the context, and tries to
// compute an InlineCaretPosition using the "caret resolution process" below:
//
// The (offset, affinity) pair is compared against each inline fragment to see
// if the corresponding caret should be placed in the fragment, using the
// |TryResolveInlineCaretPositionInXXX()| functions. These functions may return:
// - Failed, indicating that the caret must not be placed in the fragment;
// - Resolved, indicating that the care should be placed in the fragment, and
//   no further search is required. The result InlineCaretPosition is returned
//   together.
// - FoundCandidate, indicating that the caret may be placed in the fragment;
//   however, further search may find a better position. The candidate
//   InlineCaretPosition is also returned together.

enum class ResolutionType : uint8_t { kFailed, kFoundCandidate, kResolved };

struct InlineCaretPositionResolution {
  STACK_ALLOCATED();

 public:
  ResolutionType type = ResolutionType::kFailed;
  InlineCaretPosition caret_position;
};

bool CanResolveInlineCaretPositionBeforeFragment(const InlineCursor& cursor,
                                                 TextAffinity affinity) {
  if (affinity == TextAffinity::kDownstream) {
    return true;
  }
  InlineCursor current_line(cursor);
  current_line.MoveToContainingLine();
  // A fragment after line wrap must be the first logical leaf in its line.
  InlineCursor first_logical_leaf(current_line);
  first_logical_leaf.MoveToFirstLogicalLeaf();
  if (!(cursor == first_logical_leaf)) {
    return true;
  }
  InlineCursor last_line(current_line);
  last_line.MoveToPreviousLine();
  return !last_line || !last_line.Current().HasSoftWrapToNextLine();
}

bool CanResolveInlineCaretPositionAfterFragment(const InlineCursor& cursor,
                                                TextAffinity affinity) {
  if (affinity == TextAffinity::kUpstream) {
    return true;
  }
  InlineCursor current_line(cursor);
  current_line.MoveToContainingLine();
  // A fragment before line wrap must be the last logical leaf in its line.
  InlineCursor last_logical_leaf(current_line);
  last_logical_leaf.MoveToLastLogicalLeaf();
  if (!(cursor == last_logical_leaf)) {
    return true;
  }
  return !current_line.Current().HasSoftWrapToNextLine();
}

// OffsetMapping::HasBidiControlCharactersOnly().
bool HasBidiControlCharactersOnly(std::u16string_view text) {
  return std::ranges::all_of(text, [](char16_t c) {
    return u_hasBinaryProperty(c, UCHAR_BIDI_CONTROL);
  });
}

// Returns a |kFailed| resolution if |offset| doesn't belong to the text
// fragment. Otherwise, return either |kFoundCandidate| or |kResolved| depending
// on |affinity|. |text_content| is the text of the block.
InlineCaretPositionResolution TryResolveInlineCaretPositionInTextFragment(
    const InlineCursor& cursor,
    std::u16string_view text_content,
    uint32_t offset,
    TextAffinity affinity) {
  if (cursor.Current().IsGeneratedText()) {
    return {};
  }

  // A text fragment natually allows caret placement in offset range
  // [StartOffset(), EndOffset()], i.e., from before the first character to
  // after the last character.
  // Besides, leading/trailing bidi control characters are ignored since their
  // two sides are considered the same caret position. Hence, if there are n and
  // m leading and trailing bidi control characters, then the allowed offset
  // range is [StartOffset() - n, EndOffset() + m].
  // Note that we don't ignore other characters that are not in fragments. For
  // example, a trailing space of a line is not in any fragment, but its two
  // sides are still different caret positions, so we don't ignore it.
  const TextOffsetRange range = cursor.Current().TextOffset();
  if (offset < range.start && !HasBidiControlCharactersOnly(text_content.substr(
                                  offset, range.start - offset))) {
    return {};
  }
  const ComputedStyle& style = cursor.Current().Style();
  if (affinity == TextAffinity::kUpstream && offset == range.end + 1 &&
      style.NeedsTrailingSpace() &&
      style.IsCollapsibleWhiteSpace(text_content[offset - 1])) {
    // |offset| is after soft line wrap, e.g. "abc |xyz".
    return {ResolutionType::kResolved,
            {cursor, InlineCaretPositionType::kAtTextOffset, offset - 1}};
  }
  if (offset > range.end && !HasBidiControlCharactersOnly(text_content.substr(
                                range.end, offset - range.end))) {
    return {};
  }

  offset = std::clamp(offset, range.start, range.end);
  const InlineCaretPosition candidate = {
      cursor, InlineCaretPositionType::kAtTextOffset, offset};

  // Offsets in the interior of a fragment can be resolved directly.
  if (offset > range.start && offset < range.end) {
    return {ResolutionType::kResolved, candidate};
  }

  if (offset == range.start &&
      CanResolveInlineCaretPositionBeforeFragment(cursor, affinity)) {
    return {ResolutionType::kResolved, candidate};
  }

  if (offset == range.end && !cursor.Current().IsLineBreak() &&
      CanResolveInlineCaretPositionAfterFragment(cursor, affinity)) {
    return {ResolutionType::kResolved, candidate};
  }

  // We may have a better candidate
  return {ResolutionType::kFoundCandidate, candidate};
}

// Returns a |kFailed| resolution if |offset| doesn't belong to the atomic
// inline box fragment. Otherwise, return either |kFoundCandidate| or
// |kResolved| depending on |affinity|.
InlineCaretPositionResolution TryResolveInlineCaretPositionByBoxFragmentSide(
    const InlineCursor& cursor,
    const OffsetMapping& mapping,
    uint32_t offset,
    TextAffinity affinity) {
  // There is no caret position at a pseudo or generated box side.
  // TODO(xiaochengh): This leads to false negatives for, e.g., RUBY, where an
  // anonymous wrapping inline block is created.
  const Node* const node = cursor.Current().GetLayoutObject()->NonPseudoNode();
  if (!node) {
    return {};
  }

  const std::optional<uint32_t> offset_before =
      mapping.GetTextContentOffset(*node, 0);
  // We should have offset mapping for atomic inline boxes.
  DCHECK(offset_before);
  const uint32_t offset_after = *offset_before + 1;
  // TODO(xiaochengh): Ignore bidi control characters before & after the box.
  if (offset != *offset_before && offset != offset_after) {
    return {};
  }
  const bool is_before = offset == *offset_before;
  const InlineCaretPosition candidate = {
      cursor, is_before ? InlineCaretPositionType::kBeforeBox
                        : InlineCaretPositionType::kAfterBox};
  const bool is_resolved =
      is_before ? CanResolveInlineCaretPositionBeforeFragment(cursor, affinity)
                : CanResolveInlineCaretPositionAfterFragment(cursor, affinity);
  return {
      is_resolved ? ResolutionType::kResolved : ResolutionType::kFoundCandidate,
      candidate};
}

InlineCaretPositionResolution TryResolveInlineCaretPositionWithFragment(
    const InlineCursor& cursor,
    const OffsetMapping& mapping,
    std::u16string_view text_content,
    uint32_t offset,
    TextAffinity affinity) {
  if (cursor.Current().IsText()) {
    return TryResolveInlineCaretPositionInTextFragment(cursor, text_content,
                                                       offset, affinity);
  }
  if (cursor.Current().IsAtomicInline()) {
    return TryResolveInlineCaretPositionByBoxFragmentSide(cursor, mapping,
                                                          offset, affinity);
  }
  return {};
}

InlineCaretPosition AdjustInlineCaretPositionForBidiText(
    const InlineCaretPosition& caret_position) {
  if (caret_position.IsNull()) {
    return caret_position;
  }
  // Bidi adjustment is needed only for caret positions at bidi boundaries.
  // Caret positions in the middle of a text fragment can't be at bidi
  // boundaries, and hence, don't need any adjustment.
  if (caret_position.position_type == InlineCaretPositionType::kAtTextOffset) {
    const TextOffsetRange range = caret_position.cursor.Current().TextOffset();
    DCHECK_GE(caret_position.text_offset, range.start);
    DCHECK_LE(caret_position.text_offset, range.end);
    if (caret_position.text_offset != range.start &&
        caret_position.text_offset != range.end) {
      return caret_position;
    }
  }
  return AdjustForInlineCaretPositionResolution(caret_position);
}

bool IsUpstreamAfterLineBreak(const InlineCaretPosition& caret_position) {
  return caret_position.position_type ==
             InlineCaretPositionType::kAtTextOffset &&
         caret_position.cursor.Current().IsLineBreak() &&
         caret_position.text_offset ==
             caret_position.cursor.Current().TextEndOffset();
}

// There shouldn't be too many cases where we have multiple candidates. Only
// known case: either |current| or |other| is upstream after line break.
InlineCaretPosition BetterCandidateBetween(const InlineCaretPosition& current,
                                           const InlineCaretPosition& other) {
  DCHECK(other.IsNotNull());
  if (current.IsNull() || IsUpstreamAfterLineBreak(current)) {
    return other;
  }
  return current;
}

// The main function for compute an InlineCaretPosition. See the comments at the
// top of this file for details. `layout_text`, which may be null, is the text
// that the caret is in, whose fragments are to be taken if it has any.
InlineCaretPosition ComputeInlineCaretPositionIn(
    const LayoutBlockFlow& context,
    const OffsetMapping& mapping,
    std::u16string_view text_content,
    uint32_t offset,
    TextAffinity affinity,
    const LayoutText* layout_text) {
  InlineCursor cursor(context);
  InlineCaretPosition candidate;
  if (layout_text && layout_text->HasInlineFragments()) {
    cursor.MoveTo(*layout_text);
  }
  for (; cursor; cursor.MoveToNextIncludingFragmentainer()) {
    const InlineCaretPositionResolution resolution =
        TryResolveInlineCaretPositionWithFragment(cursor, mapping, text_content,
                                                  offset, affinity);
    switch (resolution.type) {
      case ResolutionType::kFailed:
        break;
      case ResolutionType::kFoundCandidate:
        candidate =
            BetterCandidateBetween(candidate, resolution.caret_position);
        break;
      case ResolutionType::kResolved:
        candidate = resolution.caret_position;
        if (!layout_text ||
            candidate.cursor.Current().GetLayoutObject() == layout_text) {
          return AdjustInlineCaretPositionForBidiText(candidate);
        }
        break;
    }
  }
  return AdjustInlineCaretPositionForBidiText(candidate);
}

// ToNodeOffsetPair(): a node that is not a text has a position on each side.
uint32_t NodeOffsetOf(const Position& position) {
  if (position.IsOffsetInAnchor()) {
    return position.OffsetInContainerNode();
  }
  if (!position.IsAfterAnchor()) {
    return 0;
  }
  const Node& node = *position.AnchorNode();
  return node.IsTextNode() ? static_cast<const Text&>(node).Length() : 1;
}

// The box in the lines that shows what is at `position`, or null: that of a
// text or of its ::first-letter, whose lines are others where it floats, or an
// atomic inline.
const LayoutObject* LayoutObjectInLinesOf(const Position& position) {
  if (position.IsNull()) {
    return nullptr;
  }
  const Node& node = *position.AnchorNode();
  const LayoutObject* const layout_object =
      AssociatedLayoutObjectOf(node, NodeOffsetOf(position));
  if (!layout_object || !layout_object->IsInInlineFormattingContext() ||
      !(layout_object->IsText() || layout_object->IsAtomicInline()) ||
      !(node.IsTextNode() || position.IsBeforeAnchor() ||
        position.IsAfterAnchor())) {
    return nullptr;
  }
  return layout_object;
}

}  // namespace

const LayoutBlockFlow* InlineFormattingContextOf(const Position& position) {
  const LayoutObject* const layout_object = LayoutObjectInLinesOf(position);
  return layout_object ? layout_object->FragmentItemsContainer() : nullptr;
}

std::optional<uint32_t> TextContentOffsetOf(const Position& position) {
  const OffsetMapping* const mapping =
      OffsetMapping::GetFor(LayoutObjectInLinesOf(position));
  return mapping ? mapping->GetTextContentOffset(*position.AnchorNode(),
                                                 NodeOffsetOf(position))
                 : std::nullopt;
}

InlineCaretPosition ComputeInlineCaretPosition(
    const PositionWithAffinity& position_with_affinity) {
  const Position& position = position_with_affinity.GetPosition();
  const LayoutBlockFlow* const context = InlineFormattingContextOf(position);
  if (!context) {
    return {};
  }
  const LayoutObject* const layout_object = LayoutObjectInLinesOf(position);
  const OffsetMapping* const mapping = OffsetMapping::GetFor(layout_object);
  if (!mapping) {
    return {};
  }

  // There is none for an empty text node.
  uint32_t offset = TextContentOffsetOf(position).value_or(0);

  // For upstream position, we use offset before ZWS to distinguish downstream
  // and upstream position when line breaking before ZWS.
  // "    Zabc" where "Z" represents zero-width-space.
  const std::u16string_view text_content =
      context->GetInlineNodeData()->text_content;
  const TextAffinity affinity = position_with_affinity.Affinity();
  if (affinity == TextAffinity::kUpstream && offset &&
      text_content[offset - 1] == u'\u200B') {
    --offset;
  }
  return ComputeInlineCaretPositionIn(
      *context, *mapping, text_content, offset, affinity,
      position.IsOffsetInAnchor() ? DynamicTo<LayoutText>(layout_object)
                                  : nullptr);
}

}  // namespace mitto
