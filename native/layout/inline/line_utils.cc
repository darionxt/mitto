// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/line_utils.h"

#include "mitto/dom/position.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"

namespace mitto {

InlineCursor ContainingLineBoxOf(const PositionWithAffinity& position) {
  const InlineCaretPosition caret_position =
      ComputeInlineCaretPosition(position);
  if (caret_position.IsNull()) {
    return InlineCursor();
  }
  InlineCursor line = caret_position.cursor;
  line.MoveToContainingLine();
  if (line && line.CurrentItem()->IsRubyAnnotationLine()) {
    line.MoveToPreviousLine();
  }
  return line;
}

bool InSameLineBox(const PositionWithAffinity& position1,
                   const PositionWithAffinity& position2) {
  const InlineCursor line_box1 = ContainingLineBoxOf(position1);
  if (!line_box1) {
    return false;
  }
  const InlineCursor line_box2 = ContainingLineBoxOf(position2);
  return line_box1 == line_box2;
}

FontHeight CalculateLeadingSpace(const LayoutUnit& line_height,
                                 const FontHeight& current_height) {
  // Blink floors the ascent's half so that its text dumps match those of its
  // legacy layout.
  LayoutUnit ascent_leading_spacing{
      ((line_height - current_height.LineHeight()) / 2).Floor()};
  LayoutUnit descent_leading_spacing =
      line_height - current_height.LineHeight() - ascent_leading_spacing;
  return FontHeight(ascent_leading_spacing, descent_leading_spacing);
}

}  // namespace mitto
