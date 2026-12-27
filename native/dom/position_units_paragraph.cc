// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/position_units_paragraph.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units_paragraph.cc

#include <algorithm>
#include <cstdint>
#include <string>

#include "base/check.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

bool NodeIsUserSelectAll(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  const ComputedStyle& style = layout_object->Style();
  return !style.IsInert() && style.UserSelect() == EUserSelect::kAll;
}

// `object`, if it is a text that the lines show some of, or null.
const LayoutText* ShownText(const LayoutObject& object) {
  const auto* const text = DynamicTo<LayoutText>(object);
  return text && text->HasNonCollapsedText() ? text : nullptr;
}

// Whether a walk goes past `node` and what is in it as one thing.
bool IsPassedAsWhole(const Node& node) {
  return EditingIgnoresContent(node) || IsDisplayInsideTable(&node);
}

// Where a paragraph ends so far.
template <typename Strategy>
struct Candidate {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit Candidate(const PositionTemplate<Strategy>& position)
      : node(position.AnchorNode()),
        type(position.AnchorType()),
        offset(position.ComputeEditingOffset()) {}

  void Set(const Node& new_node, PositionAnchorType new_type) {
    node = &new_node;
    type = new_type;
  }
  void SetOffset(const Node& new_node, uint32_t new_offset) {
    Set(new_node, PositionAnchorType::kOffsetInAnchor);
    offset = new_offset;
  }
  PositionTemplate<Strategy> ToPosition() const {
    return type == PositionAnchorType::kOffsetInAnchor
               ? PositionTemplate<Strategy>(node, offset)
               : PositionTemplate<Strategy>(node, type);
  }

  const Node* node;
  PositionAnchorType type;
  uint32_t offset;
};

// The place in `node` of an index in its text as lines show it. Where
// `text-transform` made that text longer, the place is past the character, in
// Blink too. Past the end of `node` Blink goes on with a position that is not
// valid, and the caret comes to the end of `node`, which is the place here.
template <typename Strategy>
PositionTemplate<Strategy> PositionOfShownIndex(const Node& node,
                                                size_t index) {
  return PositionTemplate<Strategy>(
      node, std::min(static_cast<uint32_t>(index),
                     PositionTemplate<Strategy>::LastOffsetInNode(node)));
}

// What holds a paragraph together.
template <typename Strategy>
struct Bounds {
  CPPGC_STACK_ALLOCATED();

 public:
  Bounds(const PositionTemplate<Strategy>& position,
         EditingBoundaryCrossingRule crossing_rule)
      : start_block(EnclosingBlock(
            PositionTemplate<Strategy>::FirstPositionInOrBeforeNode(
                *position.AnchorNode()))),
        highest_root(HighestEditableRoot(position)),
        start_node_is_editable(IsEditable(*position.AnchorNode())),
        rule(crossing_rule) {}

  bool HasOtherEditability(const Node& node) const {
    return IsEditable(node) != start_node_is_editable;
  }
  // Whether a paragraph that may not go from what is editable to what is not
  // ends at `node`.
  bool IsClosedBy(const Node& node) const {
    return rule == EditingBoundaryCrossingRule::kCannotCross &&
           !NodeIsUserSelectAll(node) && HasOtherEditability(node);
  }
  // Whether a paragraph goes past such nodes, up to the end of the outermost
  // editing host.
  bool SkipsOverOthers() const {
    return rule == EditingBoundaryCrossingRule::kCanSkipOver;
  }
  bool IsInHighestRoot(const Node& node) const {
    return highest_root && NodeTraversal::IsDescendantOf(node, *highest_root);
  }

  const Element* const start_block;
  const Node* const highest_root;
  const bool start_node_is_editable;
  const EditingBoundaryCrossingRule rule;
};

template <typename Strategy>
PositionTemplate<Strategy> StartOfParagraphAlgorithm(
    const PositionTemplate<Strategy>& position,
    EditingBoundaryCrossingRule rule) {
  const Node* const start_node = position.AnchorNode();
  if (!start_node) {
    return PositionTemplate<Strategy>();
  }
  if (IsRenderedAsNonInlineTableImageOrHR(*start_node)) {
    return PositionTemplate<Strategy>::BeforeNode(*start_node);
  }

  const Bounds<Strategy> bounds(position, rule);
  Candidate<Strategy> candidate(position);

  // Like PreviousPostOrder() in the block, but skipping children.
  const auto previous_skipping_children =
      [&bounds](const Node& node) -> const Node* {
    for (const Node* parent = &node; parent && parent != bounds.start_block;
         parent = Strategy::Parent(*parent)) {
      if (const Node* const sibling = Strategy::PreviousSibling(*parent)) {
        return sibling;
      }
    }
    return nullptr;
  };
  const auto previous = [&](const Node& node) -> const Node* {
    if (&node == start_node) {
      // For the first iteration, take the anchor type and offset into account.
      const Node* const before_position = position.ComputeNodeBeforePosition();
      if (!before_position) {
        return previous_skipping_children(node);
      }
      if (before_position != &node) {
        return before_position;
      }
    }
    return Strategy::PreviousPostOrder(node, bounds.start_block);
  };

  const Node* node = start_node;
  while (node) {
    if (bounds.IsClosedBy(*node)) {
      break;
    }
    if (bounds.SkipsOverOthers()) {
      while (node && bounds.HasOtherEditability(*node)) {
        node = previous(*node);
      }
      if (!node || !bounds.IsInHighestRoot(*node)) {
        break;
      }
    }

    const LayoutObject* const layout_object = node->GetLayoutObject();
    if (!layout_object ||
        layout_object->Style().Visibility() != EVisibility::kVisible) {
      node = previous(*node);
      continue;
    }
    if (layout_object->IsBR() || IsEnclosingBlock(*node)) {
      break;
    }

    if (const LayoutText* const layout_text = ShownText(*layout_object)) {
      if (layout_object->Style().ShouldPreserveBreaks()) {
        const std::u16string& text = layout_text->TransformedText();
        size_t index = text.size();
        if (node == start_node) {
          index = std::min<size_t>(index, candidate.offset);
        }
        while (index) {
          --index;
          if (text[index] == u'\n') {
            return PositionOfShownIndex<Strategy>(*node, index + 1);
          }
        }
      }
      candidate.SetOffset(*node, 0);
      node = previous(*node);
    } else if (IsPassedAsWhole(*node)) {
      // Only update candidate if this element is selectable. If it's inside a
      // user-select:none container, skip it to avoid setting the paragraph
      // boundary inside non-selectable content. See crbug.com/446113738.
      if (layout_object->Style().IsSelectable()) {
        candidate.Set(*node, PositionAnchorType::kBeforeAnchor);
      }
      node = previous_skipping_children(*node);
    } else {
      node = previous(*node);
    }
  }
  return candidate.ToPosition();
}

template <typename Strategy>
PositionTemplate<Strategy> EndOfParagraphAlgorithm(
    const PositionTemplate<Strategy>& position,
    EditingBoundaryCrossingRule rule) {
  const Node* const start_node = position.AnchorNode();
  if (!start_node) {
    return PositionTemplate<Strategy>();
  }
  if (IsRenderedAsNonInlineTableImageOrHR(*start_node)) {
    return PositionTemplate<Strategy>::AfterNode(*start_node);
  }

  const Bounds<Strategy> bounds(position, rule);
  Candidate<Strategy> candidate(position);

  const auto next_skipping_children =
      [&bounds](const Node& node) -> const Node* {
    return Strategy::NextSkippingChildren(node, bounds.start_block);
  };
  const auto next = [&](const Node& node) -> const Node* {
    if (&node == start_node) {
      // For the first iteration, take the anchor type and offset into account.
      const Node* const after_position = position.ComputeNodeAfterPosition();
      if (!after_position) {
        return next_skipping_children(node);
      }
      if (after_position != candidate.node) {
        return after_position;
      }
    }
    return Strategy::Next(node, bounds.start_block);
  };

  // If the first node in the paragraph is non editable, the position has
  // enclosing node as its anchor node. The following while loop breaks out
  // without iterating over next node if `node` is an enclosing block. Move to
  // next node here since it is needed only for the start node.
  const Node* node =
      start_node == bounds.start_block ? next(*start_node) : start_node;
  while (node) {
    if (bounds.IsClosedBy(*node)) {
      break;
    }
    if (bounds.SkipsOverOthers()) {
      while (node && bounds.HasOtherEditability(*node) &&
             bounds.IsInHighestRoot(*node)) {
        candidate.Set(*node, PositionAnchorType::kAfterAnchor);
        node = next_skipping_children(*node);
      }
      if (!node || !bounds.IsInHighestRoot(*node)) {
        break;
      }
    }

    const LayoutObject* const layout_object = node->GetLayoutObject();
    if (!layout_object) {
      node = next(*node);
      continue;
    }
    if (layout_object->Style().Visibility() != EVisibility::kVisible) {
      // We should skip the children of hidden elements and place the position
      // immediately after the anchor.
      candidate.Set(*node, PositionAnchorType::kAfterAnchor);
      node = next_skipping_children(*node);
      continue;
    }
    if (layout_object->IsBR() || IsEnclosingBlock(*node)) {
      break;
    }

    // TODO(editing-dev): We avoid returning a position where the layoutObject
    // can't accept the caret.
    if (const LayoutText* const layout_text = ShownText(*layout_object)) {
      if (layout_object->Style().ShouldPreserveBreaks()) {
        const size_t line_break = layout_text->TransformedText().find(
            u'\n', node == start_node ? candidate.offset : 0);
        if (line_break != std::u16string::npos) {
          return PositionOfShownIndex<Strategy>(
              *node, line_break + layout_text->TextStartOffset());
        }
      }
      candidate.SetOffset(*node, layout_text->CaretMaxOffset() +
                                     layout_text->TextStartOffset());
      node = next(*node);
    } else if (IsPassedAsWhole(*node)) {
      // Only update candidate if this element is selectable. If it's inside a
      // user-select:none container, skip it to avoid setting the paragraph
      // boundary inside non-selectable content. See crbug.com/446113738.
      if (layout_object->Style().IsSelectable()) {
        candidate.Set(*node, PositionAnchorType::kAfterAnchor);
      }
      node = next_skipping_children(*node);
    } else {
      node = next(*node);
    }
  }
  return candidate.ToPosition();
}

}  // namespace

Position StartOfParagraph(const Position& position,
                          EditingBoundaryCrossingRule rule) {
  return StartOfParagraphAlgorithm(position, rule);
}

PositionInFlatTree StartOfParagraph(const PositionInFlatTree& position,
                                    EditingBoundaryCrossingRule rule) {
  return StartOfParagraphAlgorithm(position, rule);
}

Position EndOfParagraph(const Position& position,
                        EditingBoundaryCrossingRule rule) {
  return EndOfParagraphAlgorithm(position, rule);
}

PositionInFlatTree EndOfParagraph(const PositionInFlatTree& position,
                                  EditingBoundaryCrossingRule rule) {
  return EndOfParagraphAlgorithm(position, rule);
}

bool IsStartOfParagraph(const Position& position,
                        EditingBoundaryCrossingRule rule) {
  const Position visible = CreateVisiblePosition(position).GetPosition();
  return visible.IsNotNull() &&
         visible == CreateVisiblePosition(StartOfParagraph(visible, rule))
                        .GetPosition();
}

bool IsEndOfParagraph(const Position& position,
                      EditingBoundaryCrossingRule rule) {
  const Position visible = CreateVisiblePosition(position).GetPosition();
  return visible.IsNotNull() &&
         visible ==
             CreateVisiblePosition(EndOfParagraph(visible, rule)).GetPosition();
}

}  // namespace mitto
