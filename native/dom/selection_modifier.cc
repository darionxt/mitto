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
#include "mitto/dom/local_caret_rect.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_modifier_line.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/rect.h"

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

constexpr bool IsByLineOrParagraph(TextGranularity granularity) {
  return granularity == TextGranularity::kLine ||
         granularity == TextGranularity::kParagraph;
}

// The text or the atomic inline that a caret at `position` stands at. The
// cursor is null if there is none.
InlineCursor CursorAt(const PositionInFlatTreeWithAffinity& position) {
  if (position.IsNull()) {
    return InlineCursor();
  }
  const PositionInFlatTreeWithAffinity adjusted =
      ComputeInlineAdjustedPosition(position);
  if (adjusted.IsNull()) {
    return InlineCursor();
  }
  return ComputeInlineCaretPosition(ToPositionInDomTree(adjusted)).cursor;
}

std::optional<TextDirection> DirectionAt(
    const PositionInFlatTreeWithAffinity& position) {
  const InlineCursor cursor = CursorAt(position);
  if (!cursor) {
    return std::nullopt;
  }
  return cursor.Current().ResolvedDirection();
}

// Where a caret at the focus stands. At a line break that is the side that a
// range does not reach, but for a focus where no line breaks the selection's
// own.
PositionInFlatTreeWithAffinity ComputeVisibleFocus(
    const VisibleSelectionInFlatTree& selection) {
  const PositionInFlatTree& focus = selection.Focus();
  if (selection.IsRange() && focus.AnchorNode()->GetLayoutObject() &&
      !InSameLine(
          PositionInFlatTreeWithAffinity(focus, TextAffinity::kDownstream),
          PositionInFlatTreeWithAffinity(focus, TextAffinity::kUpstream))) {
    return selection.VisibleFocus();
  }
  return CreateVisiblePosition(focus, selection.AsSelection().affinity);
}

// LineDirectionPointForBlockDirectionNavigationOf(): where along the lines a
// caret at `position` is, in the document's coordinates.
LayoutUnit LineDirectionPointOf(
    const PositionInFlatTreeWithAffinity& position) {
  const LocalCaretRect caret_rect = LocalCaretRectOfPosition(position);
  if (caret_rect.IsEmpty()) {
    return LayoutUnit();
  }
  // This ignores transforms on purpose, for now. Vertical navigation is done
  // without consulting transforms, so that 'up' in transformed text is 'up'
  // relative to the text, not absolute 'up'.
  const PhysicalOffset caret_point = LocalToAbsolutePoint(
      *caret_rect.layout_object, caret_rect.rect.MinXMinYCorner(),
      {MapCoordinatesMode::kIgnoreTransforms});
  return caret_rect.layout_object->IsHorizontalWritingMode() ? caret_point.left
                                                             : caret_point.top;
}

// The line in the first paragraph that way that is not the one of
// `passed_position`, at `line_direction_point`, or the last line there is.
PositionInFlatTreeWithAffinity AdjacentParagraphPosition(
    const PositionInFlatTreeWithAffinity& passed_position,
    LayoutUnit line_direction_point,
    Way way) {
  const auto start_of_paragraph =
      [](const PositionInFlatTreeWithAffinity& position) {
        return CreateVisiblePosition(
                   StartOfParagraph(position.GetPosition(),
                                    EditingBoundaryCrossingRule::kCanCross))
            .GetPosition();
      };
  if (passed_position.IsNull()) {
    return passed_position;
  }
  const PositionInFlatTree passed_start = start_of_paragraph(passed_position);
  PositionInFlatTreeWithAffinity position = passed_position;
  do {
    const PositionInFlatTreeWithAffinity new_position = CreateVisiblePosition(
        way == Way::kForward
            ? NextLinePosition(position, line_direction_point)
            : PreviousLinePosition(position, line_direction_point));
    if (new_position.IsNull() ||
        new_position.GetPosition() == position.GetPosition()) {
      break;
    }
    position = new_position;
  } while (start_of_paragraph(position) == passed_start);
  return position;
}

// `position`, or the edge of what `user-select: all` selects as a whole.
PositionInFlatTreeWithAffinity AdjustForUserSelectAll(
    const PositionInFlatTreeWithAffinity& position,
    Way way) {
  if (position.IsNull()) {
    return position;
  }
  const Node* const root =
      EditingStrategy::RootUserSelectAllForNode(position.AnchorNode());
  if (!root) {
    return position;
  }
  return CreateVisiblePosition(
      way == Way::kForward
          ? MostForwardCaretPosition(PositionInFlatTree::AfterNode(*root),
                                     EditingBoundaryCrossingRule::kCanCross)
          : MostBackwardCaretPosition(PositionInFlatTree::BeforeNode(*root),
                                      EditingBoundaryCrossingRule::kCanCross));
}

// Blink's SelectionModifier, which here holds one selection for one change.
class SelectionModifier {
  STACK_ALLOCATED();

 public:
  // `selection` is not none.
  SelectionModifier(const VisibleSelectionInFlatTree& selection,
                    TextGranularity granularity,
                    LayoutUnit line_direction_point)
      : selection_(selection),
        granularity_(granularity),
        line_direction_point_(line_direction_point),
        focus_(ComputeVisibleFocus(selection)) {}

  // The visible position that a move or an extension of the selection goes to,
  // or null.
  PositionInFlatTreeWithAffinity Move(
      SelectionModifyDirection direction) const {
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

  PositionInFlatTreeWithAffinity Extend(
      SelectionModifyDirection direction) const {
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
        way = FollowsTextDirection() ? user_select_all_way
                                     : WayTo(direction, TextDirection::kLtr);
        break;
    }
    return AdjustForUserSelectAll(Step(way, SelectionModifyAlteration::kExtend),
                                  user_select_all_way);
  }

 private:
  // Whether left and right are a way by the direction of the text.
  bool FollowsTextDirection() const {
    return granularity_ == TextGranularity::kCharacter ||
           granularity_ == TextGranularity::kWord ||
           granularity_ == TextGranularity::kLineBoundary;
  }

  Way WayOfMoveTo(SelectionModifyDirection side) const {
    if (!FollowsTextDirection()) {
      return WayTo(side, TextDirection::kLtr);
    }
    if (granularity_ == TextGranularity::kLineBoundary) {
      return WayTo(side, DirectionOfEnclosingBlock());
    }
    if (granularity_ == TextGranularity::kCharacter && selection_.IsRange()) {
      return WayTo(side, DirectionOfSelection());
    }
    return WayTo(side, LineDirectionOfFocus());
  }

  PositionInFlatTreeWithAffinity MoveLogically(Way way) const {
    // A range collapses to its end first.
    if (granularity_ == TextGranularity::kCharacter && selection_.IsRange()) {
      return CreateVisiblePosition(
          way == Way::kForward ? selection_.End() : selection_.Start(),
          selection_.AsSelection().affinity);
    }
    return Step(way, SelectionModifyAlteration::kMove);
  }

  PositionInFlatTreeWithAffinity Step(Way way,
                                      SelectionModifyAlteration alter) const {
    const bool is_forward = way == Way::kForward;
    const bool is_move = alter == SelectionModifyAlteration::kMove;
    const PositionInFlatTree& focus = focus_.GetPosition();
    switch (granularity_) {
      case TextGranularity::kCharacter:
        return is_forward ? NextPositionOf(focus_) : PreviousPositionOf(focus);
      case TextGranularity::kWord:
        return CreateVisiblePosition(is_forward ? NextWordPosition(focus)
                                                : PreviousWordPosition(focus));
      case TextGranularity::kSentence:
        return is_forward
                   ? CreateVisiblePosition(NextSentencePosition(focus),
                                           TextAffinity::kUpstream)
                   : CreateVisiblePosition(PreviousSentencePosition(focus));
      case TextGranularity::kLine: {
        const PositionInFlatTreeWithAffinity position =
            is_move ? PositionForPlatform() : focus_;
        return CreateVisiblePosition(
            is_forward ? NextLinePosition(position, line_direction_point_)
                       : PreviousLinePosition(position, line_direction_point_));
      }
      case TextGranularity::kParagraph:
        return AdjacentParagraphPosition(
            is_move ? PositionForPlatform() : focus_, line_direction_point_,
            way);
      case TextGranularity::kSentenceBoundary: {
        const PositionInFlatTree position = PositionForPlatform().GetPosition();
        return CreateVisiblePosition(is_forward
                                         ? EndOfSentence(position)
                                         : StartOfSentencePosition(position));
      }
      case TextGranularity::kLineBoundary: {
        const PositionInFlatTreeWithAffinity position = PositionForPlatform();
        return CreateVisiblePosition(is_forward ? LogicalEndOfLine(position)
                                                : LogicalStartOfLine(position));
      }
      case TextGranularity::kParagraphBoundary: {
        const PositionInFlatTree position = PositionForPlatform().GetPosition();
        const EditingBoundaryCrossingRule rule =
            is_move && IsEditablePosition(position)
                ? EditingBoundaryCrossingRule::kCanSkipOver
                : EditingBoundaryCrossingRule::kCannotCross;
        return CreateVisiblePosition(is_forward
                                         ? EndOfParagraph(position, rule)
                                         : StartOfParagraph(position, rule));
      }
      case TextGranularity::kDocumentBoundary: {
        const PositionInFlatTree position = PositionForPlatform().GetPosition();
        if (IsEditablePosition(position)) {
          return CreateVisiblePosition(is_forward
                                           ? EndOfEditableContent(position)
                                           : StartOfEditableContent(position));
        }
        return CreateVisiblePosition(is_forward ? EndOfDocument(position)
                                                : StartOfDocument(position));
      }
    }
    NOTREACHED();
  }

  // Linux and Windows always extend selections from the focus endpoint.
  PositionInFlatTreeWithAffinity PositionForPlatform() const {
    return selection_.IsAnchorFirst() ? selection_.VisibleEnd()
                                      : selection_.VisibleStart();
  }

  TextDirection DirectionOfEnclosingBlock() const {
    return DirectionOfEnclosingBlockOf(selection_.Focus());
  }

  // Of a range whose ends are both in text of one direction, that direction.
  TextDirection DirectionOfSelection() const {
    const std::optional<TextDirection> start_direction =
        DirectionAt(selection_.VisibleStart());
    const std::optional<TextDirection> end_direction =
        DirectionAt(selection_.VisibleEnd());
    if (start_direction && start_direction == end_direction) {
      return *start_direction;
    }
    return DirectionOfEnclosingBlock();
  }

  TextDirection LineDirectionOfFocus() const {
    InlineCursor line = CursorAt(selection_.VisibleFocus());
    if (!line) {
      return DirectionOfEnclosingBlock();
    }
    line.MoveToContainingLine();
    return line.Current().BaseDirection();
  }

  const VisibleSelectionInFlatTree selection_;
  const TextGranularity granularity_;
  // Of a change by line or paragraph.
  const LayoutUnit line_direction_point_;
  const PositionInFlatTreeWithAffinity focus_;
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

// How far down the page the middle of a caret at `position` is, or nullopt
// where no caret has a place.
std::optional<int32_t> AbsoluteCaretY(
    const PositionInFlatTreeWithAffinity& position) {
  const gfx::Rect rect = AbsoluteCaretBoundsOf(position);
  if (rect.IsEmpty()) {
    return std::nullopt;
  }
  return rect.y() + rect.height() / 2;
}

constexpr int32_t kMaxIterationForPageGranularityMovement = 1024;

}  // namespace

std::optional<ModifiedSelection> ModifySelection(
    const SelectionInDomTree& selection,
    SelectionModifyAlteration alter,
    SelectionModifyDirection direction,
    TextGranularity granularity,
    std::optional<LayoutUnit> line_direction_point) {
  const VisibleSelectionInFlatTree visible_selection =
      PrepareToModify(ToSelectionInFlatTree(selection), alter);
  if (visible_selection.IsNone()) {
    return std::nullopt;
  }

  if (!IsByLineOrParagraph(granularity)) {
    line_direction_point.reset();
  } else if (!line_direction_point) {
    line_direction_point = LineDirectionPointOf(CreateVisiblePosition(
        visible_selection.Focus(), visible_selection.AsSelection().affinity));
  }
  const SelectionModifier modifier(visible_selection, granularity,
                                   line_direction_point.value_or(LayoutUnit()));
  const bool is_move = alter == SelectionModifyAlteration::kMove;
  const PositionInFlatTreeWithAffinity position =
      is_move ? modifier.Move(direction) : modifier.Extend(direction);
  if (position.IsNull()) {
    return std::nullopt;
  }

  const VisibleSelection result(ToSelectionInDomTree(
      is_move ? SelectionInFlatTree::Collapsed(position.GetPosition(),
                                               position.Affinity())
              : SelectionInFlatTree{visible_selection.Anchor(),
                                    position.GetPosition()}));
  return ModifiedSelection{result.AsSelection(), line_direction_point};
}

std::optional<SelectionInDomTree> ModifySelectionByPage(
    const SelectionInDomTree& selection,
    SelectionModifyAlteration alter,
    int32_t vertical_distance,
    SelectionModifyDirection direction) {
  if (vertical_distance == 0) {
    return std::nullopt;
  }
  const VisibleSelectionInFlatTree visible_selection =
      PrepareToModify(ToSelectionInFlatTree(selection), alter);
  if (visible_selection.IsNone()) {
    return std::nullopt;
  }

  const bool is_up = direction == SelectionModifyDirection::kBackward;
  const bool is_move = alter == SelectionModifyAlteration::kMove;
  const TextAffinity affinity = visible_selection.AsSelection().affinity;
  const PositionInFlatTree& from =
      !is_move ? visible_selection.Focus()
               : (is_up ? visible_selection.Start() : visible_selection.End());
  const PositionInFlatTreeWithAffinity visible_from =
      CreateVisiblePosition(from, affinity);
  const PositionInFlatTreeWithAffinity start =
      is_move ? visible_from : ComputeVisibleFocus(visible_selection);
  const LayoutUnit line_direction_point = LineDirectionPointOf(visible_from);

  // Both count the way that the selection goes.
  std::optional<int32_t> start_y = AbsoluteCaretY(start);
  if (!start_y) {
    return std::nullopt;
  }
  if (is_up) {
    start_y = -*start_y;
  }
  int32_t last_y = *start_y;

  PositionInFlatTreeWithAffinity result;
  PositionInFlatTreeWithAffinity position = start;
  for (int32_t i = 0; i < kMaxIterationForPageGranularityMovement; ++i) {
    const PositionInFlatTreeWithAffinity next = CreateVisiblePosition(
        is_up ? PreviousLinePosition(position, line_direction_point)
              : NextLinePosition(position, line_direction_point));
    if (next.IsNull() || next.GetPosition() == position.GetPosition()) {
      break;
    }
    std::optional<int32_t> next_y = AbsoluteCaretY(next);
    if (!next_y) {
      break;
    }
    if (is_up) {
      next_y = -*next_y;
    }
    if (*next_y - *start_y > vertical_distance) {
      break;
    }
    if (*next_y >= last_y) {
      last_y = *next_y;
      result = next;
    }
    position = next;
  }
  if (result.IsNull()) {
    return std::nullopt;
  }

  return VisibleSelection(
             ToSelectionInDomTree(
                 is_move ? SelectionInFlatTree::Collapsed(
                               result.GetPosition(),
                               is_up ? TextAffinity::kUpstream
                                     : TextAffinity::kDownstream)
                         : SelectionInFlatTree{visible_selection.Anchor(),
                                               result.GetPosition()}))
      .AsSelection();
}

}  // namespace mitto
