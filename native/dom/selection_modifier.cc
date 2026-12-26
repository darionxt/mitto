// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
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
// Upstream: third_party/blink/renderer/core/editing/selection_modifier.cc

#include "mitto/dom/selection_modifier.h"

#include <stdint.h>

#include <optional>

#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/inline_box_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

// Where in the text's order to go.
enum class Way : uint8_t { kBackward, kForward };

constexpr Way Opposite(Way way) {
  return way == Way::kForward ? Way::kBackward : Way::kForward;
}

// The way to the right in text of `direction`, or to the left.
constexpr Way WayTo(SelectionModifyDirection side, TextDirection direction) {
  return (side == SelectionModifyDirection::kRight) == IsLtr(direction)
             ? Way::kForward
             : Way::kBackward;
}

// The text or the atomic inline that a caret at `position` stands at. The
// cursor is null if there is none.
InlineCursor CursorAt(const PositionInFlatTree& position,
                      TextAffinity affinity) {
  if (position.IsNull()) {
    return InlineCursor();
  }
  const PositionInFlatTreeWithAffinity adjusted = ComputeInlineAdjustedPosition(
      PositionInFlatTreeWithAffinity(position, affinity));
  if (adjusted.IsNull()) {
    return InlineCursor();
  }
  return ComputeInlineCaretPosition(
             PositionWithAffinity(ToPositionInDomTree(adjusted.GetPosition()),
                                  adjusted.Affinity()))
      .cursor;
}

std::optional<TextDirection> DirectionAt(const PositionInFlatTree& position,
                                         TextAffinity affinity) {
  const InlineCursor cursor = CursorAt(position, affinity);
  if (!cursor) {
    return std::nullopt;
  }
  return cursor.Current().ResolvedDirection();
}

// `position`, or the edge of what `user-select: all` selects as a whole.
PositionInFlatTree AdjustForUserSelectAll(const PositionInFlatTree& position,
                                          Way way) {
  if (position.IsNull()) {
    return position;
  }
  const Node* const root =
      EditingStrategy::RootUserSelectAllForNode(position.AnchorNode());
  if (!root) {
    return position;
  }
  return CanonicalPositionOf(
      way == Way::kForward
          ? MostForwardCaretPosition(PositionInFlatTree::AfterNode(*root),
                                     EditingBoundaryCrossingRule::kCanCross)
          : MostBackwardCaretPosition(PositionInFlatTree::BeforeNode(*root),
                                      EditingBoundaryCrossingRule::kCanCross));
}

// Blink's SelectionModifier, which here holds one selection for one change. A
// visible position is its canonical position.
class SelectionModifier {
  STACK_ALLOCATED();

 public:
  // `selection` is not none.
  SelectionModifier(const VisibleSelectionInFlatTree& selection,
                    TextGranularity granularity)
      : selection_(selection),
        granularity_(granularity),
        focus_(CanonicalPositionOf(selection.Focus())) {}

  // The canonical position that a move or an extension of the selection goes
  // to, or null.
  PositionInFlatTree Move(SelectionModifyDirection direction) const {
    switch (direction) {
      case SelectionModifyDirection::kForward:
        return MoveLogically(Way::kForward);
      case SelectionModifyDirection::kBackward:
        return MoveLogically(Way::kBackward);
      case SelectionModifyDirection::kLeft:
      case SelectionModifyDirection::kRight:
        return MoveLogically(WayOfMoveTo(direction));
    }
    NOTREACHED();
  }

  PositionInFlatTree Extend(SelectionModifyDirection direction) const {
    const TextDirection block_direction = DirectionOfEnclosingBlock();
    Way way = Way::kForward;
    Way user_select_all_way = Way::kForward;
    switch (direction) {
      case SelectionModifyDirection::kForward:
      case SelectionModifyDirection::kBackward:
        way = direction == SelectionModifyDirection::kForward ? Way::kForward
                                                              : Way::kBackward;
        user_select_all_way = IsLtr(block_direction) ? way : Opposite(way);
        break;
      case SelectionModifyDirection::kLeft:
      case SelectionModifyDirection::kRight:
        user_select_all_way = WayTo(direction, block_direction);
        // TODO(editing-dev): implement all of the others?
        way = IsByCharacterOrWord() ? user_select_all_way
                                    : WayTo(direction, TextDirection::kLtr);
        break;
    }
    return AdjustForUserSelectAll(ExtendLogically(way), user_select_all_way);
  }

 private:
  bool IsByCharacterOrWord() const {
    return granularity_ == TextGranularity::kCharacter ||
           granularity_ == TextGranularity::kWord;
  }

  Way WayOfMoveTo(SelectionModifyDirection side) const {
    if (!IsByCharacterOrWord()) {
      return WayTo(side, TextDirection::kLtr);
    }
    if (granularity_ == TextGranularity::kCharacter && selection_.IsRange()) {
      return WayTo(side, DirectionOfSelection());
    }
    return WayTo(side, LineDirectionOfFocus());
  }

  PositionInFlatTree MoveLogically(Way way) const {
    // A range collapses to its end first.
    if (granularity_ == TextGranularity::kCharacter && selection_.IsRange()) {
      return CanonicalPositionOf(way == Way::kForward ? selection_.End()
                                                      : selection_.Start());
    }
    return ExtendLogically(way);
  }

  PositionInFlatTree ExtendLogically(Way way) const {
    const bool is_forward = way == Way::kForward;
    switch (granularity_) {
      case TextGranularity::kCharacter:
        return is_forward ? NextPositionOf(focus_) : PreviousPositionOf(focus_);
      case TextGranularity::kWord:
        return CanonicalPositionOf(is_forward ? NextWordPosition(focus_)
                                              : PreviousWordPosition(focus_));
      case TextGranularity::kSentence:
        return CanonicalPositionOf(is_forward
                                       ? NextSentencePosition(focus_)
                                       : PreviousSentencePosition(focus_));
      case TextGranularity::kSentenceBoundary: {
        const PositionInFlatTree position = PositionForPlatform();
        return CanonicalPositionOf(is_forward
                                       ? EndOfSentence(position)
                                       : StartOfSentencePosition(position));
      }
      case TextGranularity::kDocumentBoundary: {
        const PositionInFlatTree position = PositionForPlatform();
        if (IsEditablePosition(position)) {
          return CanonicalPositionOf(is_forward
                                         ? EndOfEditableContent(position)
                                         : StartOfEditableContent(position));
        }
        return CanonicalPositionOf(is_forward ? EndOfDocument(position)
                                              : StartOfDocument(position));
      }
    }
    NOTREACHED();
  }

  // Linux and Windows always extend selections from the focus endpoint.
  PositionInFlatTree PositionForPlatform() const {
    return CanonicalPositionOf(selection_.IsAnchorFirst() ? selection_.End()
                                                          : selection_.Start());
  }

  TextDirection DirectionOfEnclosingBlock() const {
    return DirectionOfEnclosingBlockOf(selection_.Focus());
  }

  // Of a range whose ends are both in text of one direction, that direction.
  TextDirection DirectionOfSelection() const {
    const std::optional<TextDirection> start_direction = DirectionAt(
        CanonicalPositionOf(selection_.Start()), TextAffinity::kDownstream);
    const std::optional<TextDirection> end_direction = DirectionAt(
        CanonicalPositionOf(selection_.End()), TextAffinity::kUpstream);
    if (start_direction && start_direction == end_direction) {
      return *start_direction;
    }
    return DirectionOfEnclosingBlock();
  }

  TextDirection LineDirectionOfFocus() const {
    // At a soft line break, VisibleFocus() has the focus of a range on the line
    // that the range does not reach.
    InlineCursor line =
        CursorAt(focus_, selection_.IsRange() && !selection_.IsAnchorFirst()
                             ? TextAffinity::kUpstream
                             : TextAffinity::kDownstream);
    if (!line) {
      return DirectionOfEnclosingBlock();
    }
    line.MoveToContainingLine();
    return line.Current().BaseDirection();
  }

  const VisibleSelectionInFlatTree selection_;
  const TextGranularity granularity_;
  // Where a caret at the focus stands.
  const PositionInFlatTree focus_;
};

// PrepareToModifySelection(): the anchor and the focus of a range that is
// extended are where the ends of the visible selection are.
VisibleSelectionInFlatTree PrepareToModify(const SelectionInFlatTree& selection,
                                           SelectionModifyAlteration alter) {
  const VisibleSelectionInFlatTree visible_selection(selection);
  if (alter == SelectionModifyAlteration::kMove ||
      !visible_selection.IsRange()) {
    return visible_selection;
  }
  // Make anchor and focus match start and end so we extend the user-visible
  // selection. This only matters for cases where anchor and focus point to
  // different positions than start and end (e.g. after a double-click to
  // select a word).
  return VisibleSelectionInFlatTree(SelectionInFlatTree{
      visible_selection.Anchor(), visible_selection.Focus()});
}

}  // namespace

std::optional<SelectionInDomTree> ModifySelection(
    const SelectionInDomTree& selection,
    SelectionModifyAlteration alter,
    SelectionModifyDirection direction,
    TextGranularity granularity) {
  const VisibleSelectionInFlatTree visible_selection =
      PrepareToModify(ToSelectionInFlatTree(selection), alter);
  if (visible_selection.IsNone()) {
    return std::nullopt;
  }

  const SelectionModifier modifier(visible_selection, granularity);
  const bool is_move = alter == SelectionModifyAlteration::kMove;
  const PositionInFlatTree position =
      is_move ? modifier.Move(direction) : modifier.Extend(direction);
  if (position.IsNull()) {
    return std::nullopt;
  }

  const VisibleSelection result(ToSelectionInDomTree(
      is_move ? SelectionInFlatTree::Collapsed(position)
              : SelectionInFlatTree{visible_selection.Anchor(), position}));
  return SelectionInDomTree{result.Anchor(), result.Focus()};
}

}  // namespace mitto
