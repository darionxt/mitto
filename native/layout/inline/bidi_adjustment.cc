// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/bidi_adjustment.cc

#include "mitto/layout/inline/bidi_adjustment.h"

#include <stdint.h>

#include <optional>

#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/style/computed_style_constants.h"
#include "third_party/icu/source/common/unicode/ubidi.h"

namespace mitto {

namespace {

// The left or right side of a leaf inline box, and the way there. For example,
// with text box "abc", "|abc" is the left side, and "abc|" is the right side.
enum class Side : uint8_t { kLeft, kRight };

constexpr Side Opposite(Side side) {
  return side == Side::kLeft ? Side::kRight : Side::kLeft;
}

enum class LineBreaks : uint8_t { kCount, kIgnore };

// Blink's AbstractInlineBox: a text or an atomic inline of a line, or null.
class LeafBox {
  STACK_ALLOCATED();

 public:
  LeafBox() = default;
  explicit LeafBox(const InlineCursor& cursor)
      : line_cursor_(LineOf(cursor).CursorForDescendants()) {
    line_cursor_.MoveTo(cursor);
  }

  bool IsNull() const { return line_cursor_.IsNull(); }
  bool IsNotNull() const { return line_cursor_.IsNotNull(); }
  bool operator==(const LeafBox& other) const {
    return line_cursor_ == other.line_cursor_;
  }

  // Returns containing block rooted cursor instead of line rooted cursor for
  // ease of handling, e.g. equality check, move to next/previous line, etc.
  InlineCursor GetCursor() const {
    return line_cursor_.CursorForMovingAcrossFragmentainer();
  }
  UBiDiLevel BidiLevel() const { return line_cursor_.Current().BidiLevel(); }
  TextDirection Direction() const {
    return line_cursor_.Current().ResolvedDirection();
  }
  TextDirection ParagraphDirection() const {
    return LineOf(line_cursor_).Current().BaseDirection();
  }

  // The next one to that side, or null at the end of the line.
  LeafBox Neighbor(Side side,
                   LineBreaks line_breaks = LineBreaks::kCount) const {
    InlineCursor cursor(line_cursor_);
    if (line_breaks == LineBreaks::kIgnore) {
      if (side == Side::kLeft) {
        cursor.MoveToPreviousInlineLeafIgnoringLineBreak();
      } else {
        cursor.MoveToNextInlineLeafIgnoringLineBreak();
      }
    } else if (side == Side::kLeft) {
      cursor.MoveToPreviousInlineLeaf();
    } else {
      cursor.MoveToNextInlineLeaf();
    }
    return cursor ? LeafBox(cursor) : LeafBox();
  }

 private:
  // Returns containing line box of |cursor| even if |cursor| is scoped inside
  // line.
  static InlineCursor LineOf(const InlineCursor& cursor) {
    InlineCursor line;
    line.MoveTo(cursor);
    line.MoveToContainingLine();
    return line;
  }

  // Because MoveToContainingLine() isn't cheap and we avoid to call each
  // MoveTo{Next,Previous}InlineLeaf(), we hold containing line rooted cursor
  // instead of containing block rooted cursor.
  InlineCursor line_cursor_;
};

struct LeafBoxSide {
  STACK_ALLOCATED();

 public:
  LeafBox box;
  Side side;
};

// Returns whether |caret_position| is at the left or right side of fragment.
Side SideOf(const InlineCaretPosition& caret_position) {
  const InlineCursorPosition& current = caret_position.cursor.Current();
  bool is_at_start = false;
  switch (caret_position.position_type) {
    case InlineCaretPositionType::kBeforeBox:
      is_at_start = true;
      break;
    case InlineCaretPositionType::kAfterBox:
      break;
    case InlineCaretPositionType::kAtTextOffset:
      is_at_start = caret_position.text_offset == current.TextStartOffset();
      DCHECK(is_at_start ||
             caret_position.text_offset == current.TextEndOffset());
      break;
  }
  return is_at_start == IsLtr(current.ResolvedDirection()) ? Side::kLeft
                                                           : Side::kRight;
}

InlineCaretPosition ToInlineCaretPosition(const LeafBoxSide& box_side) {
  const bool is_at_start =
      IsLtr(box_side.box.Direction()) == (box_side.side == Side::kLeft);
  const InlineCursor cursor = box_side.box.GetCursor();
  if (!cursor.Current().IsText()) {
    return {cursor, is_at_start ? InlineCaretPositionType::kBeforeBox
                                : InlineCaretPositionType::kAfterBox};
  }
  return {cursor, InlineCaretPositionType::kAtTextOffset,
          is_at_start ? cursor.Current().TextStartOffset()
                      : cursor.Current().TextEndOffset()};
}

// Traverses from |start|, and returns the first box with bidi level less than
// or equal to |bidi_level| (excluding |start| itself). Returns a null box when
// such a box doesn't exist.
LeafBox FindBidiRun(const LeafBox& start, UBiDiLevel bidi_level, Side way) {
  LeafBox runner = start.Neighbor(way);
  while (runner.IsNotNull() && runner.BidiLevel() > bidi_level) {
    runner = runner.Neighbor(way);
  }
  return runner;
}

// Traverses from |start|, and returns the last box with bidi level of at least
// |least_bidi_level| (including |start| itself).
LeafBox FindBoundaryOfBidiRun(const LeafBox& start,
                              UBiDiLevel least_bidi_level,
                              Side way,
                              LineBreaks line_breaks) {
  LeafBox last_runner = start;
  for (LeafBox runner = start.Neighbor(way, line_breaks);
       runner.IsNotNull() && runner.BidiLevel() >= least_bidi_level;
       runner = runner.Neighbor(way, line_breaks)) {
    last_runner = runner;
  }
  return last_runner;
}

// Returns true if |box| starts different direction of embedded text run.
// See [1] for details.
// [1] UNICODE BIDIRECTIONAL ALGORITHM, http://unicode.org/reports/tr9/
// TODO(editing-dev): Try to unify the algorithms for both directions.
bool IsStartOfDifferentDirection(const LeafBox& box, Side forward) {
  const LeafBox backward_box = box.Neighbor(Opposite(forward));
  if (backward_box.IsNull()) {
    return true;
  }
  if (forward == Side::kLeft) {
    return backward_box.BidiLevel() >= box.BidiLevel();
  }
  return backward_box.Direction() == box.Direction() ||
         backward_box.BidiLevel() > box.BidiLevel();
}

// `box` is of the line's own direction.
LeafBoxSide AdjustForPrimaryDirection(const LeafBox& box, Side forward) {
  const Side backward = Opposite(forward);
  if (IsStartOfDifferentDirection(box, forward)) {
    return {box, backward};
  }

  const UBiDiLevel level = box.Neighbor(backward).BidiLevel();
  const LeafBox forward_box = FindBidiRun(box, level, forward);

  // For example, abc FED 123 ^ CBA when adjusting right side of 123
  if (forward_box.IsNotNull() && forward_box.BidiLevel() == level) {
    return {box, backward};
  }

  // For example, abc 123 ^ CBA when adjusting right side of 123
  return {FindBoundaryOfBidiRun(box, level, backward, LineBreaks::kCount),
          backward};
}

// The caret is at the side of `box` that is opposite to `forward`.
LeafBoxSide AdjustFor(const LeafBox& box, Side forward) {
  if (box.Direction() == box.ParagraphDirection()) {
    return AdjustForPrimaryDirection(box, forward);
  }

  const Side backward = Opposite(forward);
  const UBiDiLevel level = box.BidiLevel();
  const LeafBox backward_box = box.Neighbor(backward, LineBreaks::kIgnore);
  if (backward_box.IsNull() || backward_box.BidiLevel() < level) {
    // Backward side of a secondary run. Set to the forward side of the entire
    // run.
    return {FindBoundaryOfBidiRun(box, level, forward, LineBreaks::kIgnore),
            forward};
  }

  if (backward_box.BidiLevel() == level) {
    return {box, backward};
  }

  // Forward side of a "tertiary" run. Set to the backward side of that run.
  return {FindBoundaryOfBidiRun(box, static_cast<UBiDiLevel>(level + 1),
                                backward, LineBreaks::kIgnore),
          backward};
}

// Blink's HitTestAdjuster. The point is at the side of `box` that is opposite
// to `forward`.
// TODO(editing-dev): Fix handling of left on 12CBA
LeafBoxSide AdjustHitTestFor(const LeafBox& box, Side forward) {
  const Side backward = Opposite(forward);
  if (box.Direction() == box.ParagraphDirection()) {
    return {box, backward};
  }

  const UBiDiLevel level = box.BidiLevel();
  const LeafBox backward_box = box.Neighbor(backward, LineBreaks::kIgnore);
  if (backward_box.IsNotNull() && backward_box.BidiLevel() == level) {
    return {box, backward};
  }

  if (backward_box.IsNotNull() && backward_box.BidiLevel() > level) {
    // e.g. left of B in aDC12BAb when adjusting left side
    return {
        FindBoundaryOfBidiRun(backward_box, static_cast<UBiDiLevel>(level + 1),
                              backward, LineBreaks::kIgnore),
        forward};
  }

  // e.g. left of D in aDC12BAb when adjusting left side
  const LeafBox forward_most_box =
      FindBoundaryOfBidiRun(box, level, forward, LineBreaks::kIgnore);
  return {forward_most_box,
          box.Direction() == forward_most_box.Direction() ? forward : backward};
}

// Whether |caret_position| is at the start or end of its fragment.
bool IsAtFragmentEdge(const InlineCaretPosition& caret_position) {
  if (caret_position.position_type != InlineCaretPositionType::kAtTextOffset) {
    return true;
  }
  const InlineCursorPosition& current = caret_position.cursor.Current();
  return caret_position.text_offset == current.TextStartOffset() ||
         caret_position.text_offset == current.TextEndOffset();
}

// Blink's RangeSelectionAdjuster::RenderedPosition: the box that a caret is in,
// and the side of a run of text that it is at, if it is at one.
class RenderedPosition {
  STACK_ALLOCATED();

 public:
  explicit RenderedPosition(const InlineCaretPosition& caret_position) {
    if (caret_position.IsNull()) {
      return;
    }
    box_ = LeafBox(caret_position.cursor);
    if (!IsAtFragmentEdge(caret_position)) {
      return;
    }

    // When at bidi boundary, ensure that |box_| belongs to the higher-level
    // bidi run.
    // For example, abc FED |ghi should be changed into abc FED| ghi, and
    // abc| FED ghi into abc |FED ghi.
    const Side side = SideOf(caret_position);
    const LeafBox neighbor = box_.Neighbor(side, LineBreaks::kIgnore);
    if (neighbor.IsNotNull() && neighbor.BidiLevel() > box_.BidiLevel()) {
      box_ = neighbor;
      boundary_ = Opposite(side);
    } else if (neighbor.IsNull() || neighbor.BidiLevel() != box_.BidiLevel()) {
      boundary_ = side;
    }
  }

  bool operator==(const RenderedPosition& other) const {
    return box_ == other.box_ && boundary_ == other.boundary_;
  }

  bool IsNull() const { return box_.IsNull(); }
  bool AtBidiBoundary() const { return boundary_.has_value(); }

  // Given |other|, which is a boundary of a bidi run, returns true if |this|
  // can be the other boundary of that run by checking some conditions.
  bool IsPossiblyOtherBoundaryOf(const RenderedPosition& other) const {
    DCHECK(other.AtBidiBoundary());
    return AtBidiBoundary() && boundary_ != other.boundary_ &&
           box_.BidiLevel() >= other.box_.BidiLevel();
  }

  // Callable only when |this| is at boundary of a bidi run. Returns true if
  // |other| is in that bidi run.
  bool BidiRunContains(const RenderedPosition& other) const {
    DCHECK(AtBidiBoundary());
    DCHECK(!other.IsNull());
    const UBiDiLevel level = box_.BidiLevel();
    return level <= other.box_.BidiLevel() &&
           box_ == FindBoundaryOfBidiRun(other.box_, level, *boundary_,
                                         LineBreaks::kIgnore);
  }

  InlineCaretPosition GetPosition() const {
    DCHECK(AtBidiBoundary());
    return ToInlineCaretPosition(LeafBoxSide{box_, *boundary_});
  }

 private:
  LeafBox box_;
  std::optional<Side> boundary_;
};

}  // namespace

InlineCaretPosition AdjustForInlineCaretPositionResolution(
    const InlineCaretPosition& caret_position) {
  return ToInlineCaretPosition(AdjustFor(LeafBox(caret_position.cursor),
                                         Opposite(SideOf(caret_position))));
}

InlineCaretPosition AdjustForHitTest(
    const InlineCaretPosition& caret_position) {
  return ToInlineCaretPosition(AdjustHitTestFor(
      LeafBox(caret_position.cursor), Opposite(SideOf(caret_position))));
}

std::optional<AdjustedRangeEnd> AdjustForRangeSelection(
    const InlineCaretPosition& anchor,
    const InlineCaretPosition& focus) {
  const RenderedPosition rendered_anchor(anchor);
  const RenderedPosition rendered_focus(focus);
  if (rendered_anchor.IsNull() || rendered_focus.IsNull() ||
      rendered_anchor == rendered_focus) {
    return std::nullopt;
  }
  if (rendered_anchor.AtBidiBoundary()) {
    if (rendered_focus.IsPossiblyOtherBoundaryOf(rendered_anchor) ||
        !rendered_anchor.BidiRunContains(rendered_focus)) {
      return std::nullopt;
    }
    return AdjustedRangeEnd{.is_anchor = true,
                            .position = rendered_anchor.GetPosition()};
  }
  if (!rendered_focus.AtBidiBoundary() ||
      !rendered_focus.BidiRunContains(rendered_anchor)) {
    return std::nullopt;
  }
  return AdjustedRangeEnd{.is_anchor = false,
                          .position = rendered_focus.GetPosition()};
}

}  // namespace mitto
