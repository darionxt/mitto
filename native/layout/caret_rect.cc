// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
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
//
// Upstream: third_party/blink/renderer/core/layout/inline/caret_rect.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc

#include "mitto/layout/caret_rect.h"

#include <algorithm>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/node.h"
#include "mitto/dom/window.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_font.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

namespace {

// LocalFrameView::BarCaretWidth().
LayoutUnit BarCaretWidth(const LayoutObject& object) {
  const Window* const window = object.GetDocument().DefaultView();
  // The display's scale alone, without the zoom of a frame's element.
  return LayoutUnit(std::max(
      1.0f, window ? static_cast<float>(window->Start().scale) : 1.0f));
}

TextDirection ResolvedDirection(const InlineCursor& cursor) {
  if (cursor.Current().IsText() || cursor.Current().IsAtomicInline()) {
    return cursor.Current().ResolvedDirection();
  }
  InlineCursor line_box(cursor);
  line_box.MoveToContainingLine();
  return line_box.Current().BaseDirection();
}

// Whether text of `text_align` starts at the right or ends there, in a block of
// `direction`.
bool IsAlignedRight(ETextAlign text_align, TextDirection direction) {
  switch (text_align) {
    case ETextAlign::kRight:
    case ETextAlign::kWebkitRight:
      return true;
    case ETextAlign::kLeft:
    case ETextAlign::kWebkitLeft:
    case ETextAlign::kCenter:
    case ETextAlign::kWebkitCenter:
      return false;
    case ETextAlign::kJustify:
    case ETextAlign::kStart:
    case ETextAlign::kMatchParent:
      return IsRtl(direction);
    case ETextAlign::kEnd:
      return IsLtr(direction);
  }
  NOTREACHED();
}

LayoutUnit ClampAndRound(LayoutUnit value, LayoutUnit min, LayoutUnit max) {
  const LayoutUnit min_ceil(min.Ceil());
  const LayoutUnit max_floor(max.Floor());
  if (min_ceil >= max_floor) {
    return max_floor;
  }
  return LayoutUnit(std::clamp(value, min_ceil, max_floor).Round());
}

PhysicalRect ComputeLocalCaretRectAtTextOffset(const InlineCursor& cursor,
                                               uint32_t offset) {
  const InlineCursorPosition& current = cursor.Current();
  DCHECK(current.IsText());
  const LayoutUnit caret_width = BarCaretWidth(*current.GetLayoutObject());
  const ComputedStyle& style = current.Style();
  const WritingModeConverter converter(
      {style.GetWritingMode(), TextDirection::kLtr}, current.Size());

  // Adjust the location to be relative to the inline formatting context.
  LogicalRect caret_rect;
  caret_rect.size.inline_size = caret_width;
  caret_rect.size.block_size = converter.ToLogical(current.Size()).block_size;
  caret_rect.offset.inline_offset = cursor.CaretInlinePositionForOffset(offset);
  if (cursor.CurrentItem()->IsSvgText()) {
    caret_rect.offset.inline_offset /= cursor.CurrentItem()->SvgScalingFactor();
  }
  if (!current.IsLineBreak()) {
    caret_rect.offset.inline_offset -= caret_width / 2;
  }
  PhysicalRect result = converter.ToPhysical(caret_rect);
  result.offset += current.OffsetInContainerFragment();
  if (const auto* const text_combine =
          DynamicTo<LayoutTextCombine>(current.GetLayoutObject()->Parent())) {
    result.offset = text_combine->AdjustOffsetForLocalCaretRect(result.offset);
  }

  const PhysicalBoxFragment& fragment = cursor.ContainerFragment();
  InlineCursor line_box(cursor);
  line_box.MoveToContainingLine();
  const PhysicalRect line_box_rect =
      line_box.Current().RectInContainerFragment();

  // For horizontal text, adjust the location in the x direction to ensure that
  // it completely falls in the union of line box and containing block, and then
  // round it to the nearest pixel.
  if (style.IsHorizontalWritingMode()) {
    const InlineBreakToken* const break_token =
        line_box.Current().GetInlineBreakToken();
    const bool is_last_line = !break_token || break_token->IsForcedBreak();
    if (IsAlignedRight(fragment.Style().GetTextAlign(is_last_line),
                       line_box.Current().BaseDirection())) {
      result.SetX(ClampAndRound(result.X(),
                                std::min(LayoutUnit(), line_box_rect.X()),
                                line_box_rect.Right() - caret_width));
    } else {
      result.SetX(
          ClampAndRound(result.X(), line_box_rect.X(),
                        std::max(fragment.Size().width, line_box_rect.Right()) -
                            caret_width));
    }
    return result;
  }

  // Similar adjustment and rounding for vertical text.
  result.SetY(ClampAndRound(
      result.Y(), std::min(LayoutUnit(), line_box_rect.Y()),
      std::max(fragment.Size().height, line_box_rect.Bottom()) - caret_width));
  return result;
}

PhysicalRect ComputeLocalCaretRectByBoxSide(
    const InlineCursor& cursor,
    InlineCaretPositionType position_type) {
  const InlineCursorPosition& current = cursor.Current();
  InlineCursor line_box(cursor);
  line_box.MoveToContainingLine();
  DCHECK(line_box);
  const bool is_atomic_inline = current.IsAtomicInline();
  const WritingModeConverter converter(
      {current.Style().GetWritingMode(), TextDirection::kLtr},
      is_atomic_inline ? current.Size() : cursor.ContainerFragment().Size());
  const LogicalRect line_rect =
      converter.ToLogical(line_box.Current().RectInContainerFragment());
  const LogicalRect item_rect =
      converter.ToLogical(current.RectInContainerFragment());

  // The caret of an atomic inline is in the coordinates of its box, and any
  // other in those of the block.
  LogicalRect caret_rect;
  caret_rect.size.inline_size = BarCaretWidth(*current.GetLayoutObject());
  caret_rect.size.block_size = line_rect.size.block_size;
  caret_rect.offset.block_offset = line_rect.offset.block_offset;
  if (is_atomic_inline) {
    caret_rect.offset.block_offset -= item_rect.offset.block_offset;
  } else {
    caret_rect.offset.inline_offset = item_rect.offset.inline_offset;
  }
  const bool is_ltr = IsLtr(ResolvedDirection(cursor));
  if (is_ltr != (position_type == InlineCaretPositionType::kBeforeBox)) {
    caret_rect.offset.inline_offset +=
        item_rect.size.inline_size - caret_rect.size.inline_size;
  }
  return converter.ToPhysical(caret_rect);
}

LayoutUnit FontHeightOf(const LayoutObject& object) {
  return object.Style()
      .GetFont()
      ->GetFont()
      .PrimaryFont()
      .metrics()
      .GetFontHeight()
      .LineHeight();
}

// BorderOutsets() and PaddingOutsets(). The padding of an inline box in percent
// counts as none.
PhysicalBoxStrut BorderPaddingOf(const LayoutObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->BorderOutsets() + box->PaddingOutsets();
  }
  const ComputedStyle& style = object.Style();
  const auto border_padding = [](int border, const Length& padding) {
    return LayoutUnit(border) + MinimumValueForLength(padding, LayoutUnit());
  };
  return PhysicalBoxStrut(
      border_padding(style.BorderTopWidth(), style.PaddingTop()),
      border_padding(style.BorderRightWidth(), style.PaddingRight()),
      border_padding(style.BorderBottomWidth(), style.PaddingBottom()),
      border_padding(style.BorderLeftWidth(), style.PaddingLeft()));
}

LogicalRect LocalCaretRectForEmptyElement(const LayoutObject& object,
                                          const BoxStrut& border_padding,
                                          LayoutUnit inline_size,
                                          LayoutUnit text_indent_offset) {
  // FIXME: This does not take into account either :first-line or :first-letter
  // However, as soon as some content is entered, the line boxes will be
  // constructed and this kludge is not called any more. So only the caret size
  // of an empty :first-line'd block is wrong. I think we can live with that.
  const ComputedStyle& style = object.FirstLineStyleRef();
  const bool is_ltr = IsLtr(style.Direction());
  ETextAlign text_align = style.GetTextAlign();
  TextDirection align_direction = style.Direction();
  if (text_align == ETextAlign::kMatchParent) {
    if (const LayoutObject* const parent = object.Parent()) {
      text_align = parent->Style().GetTextAlign();
      align_direction = parent->Style().Direction();
    } else {
      text_align = ETextAlign::kStart;
    }
    if (text_align == ETextAlign::kMatchParent) {
      text_align = ETextAlign::kLeft;
    }
  }

  const LogicalSize caret_size(BarCaretWidth(object), FontHeightOf(object));
  const LayoutUnit max_x = inline_size - border_padding.inline_end;
  LayoutUnit x = border_padding.inline_start;
  if (IsAlignedRight(text_align, align_direction)) {
    x = max_x - caret_size.inline_size;
    if (!is_ltr) {
      x -= text_indent_offset;
    }
  } else if (text_align == ETextAlign::kCenter ||
             text_align == ETextAlign::kWebkitCenter) {
    x = (x + max_x) / 2;
    if (is_ltr) {
      x += text_indent_offset / 2;
    } else {
      x -= text_indent_offset / 2;
    }
  } else if (is_ltr) {
    x += text_indent_offset;
  }
  x = std::min(x, (max_x - caret_size.inline_size).ClampNegativeToZero());

  const LayoutUnit free_space =
      style.ComputedLineHeightAsFixed() - caret_size.block_size;
  return LogicalRect(
      LogicalOffset(x, border_padding.block_start + free_space / 2),
      caret_size);
}

LayoutUnit TextIndentOffset(const LayoutBlock& block) {
  const ComputedStyle& style = block.Style();
  const Length& length = style.TextIndent();
  if (length.IsZero() || style.IsTextIndentHanging()) {
    return LayoutUnit();
  }
  // ContentLogicalWidth().
  PhysicalRect content_box = block.PhysicalPaddingBoxRect();
  content_box.Contract(block.PaddingOutsets());
  return MinimumValueForLength(length, style.IsHorizontalWritingMode()
                                           ? content_box.Width()
                                           : content_box.Height());
}

PhysicalRect LocalCaretRectOfInline(const LayoutInline& layout_inline) {
  if (layout_inline.FirstChild()) {
    // This condition is possible if the LayoutInline is at an editing boundary,
    // i.e. the visible position is:
    //   <LayoutInline editingBoundary=true>|<LayoutText>
    //   </LayoutText></LayoutInline>
    // FIXME: need to figure out how to make this return a valid rect, note that
    // there are no line boxes created in the above case.
    return PhysicalRect();
  }

  const WritingDirectionMode writing_direction(
      layout_inline.Style().GetWritingMode(), TextDirection::kLtr);
  const BoxStrut border_padding =
      BorderPaddingOf(layout_inline).ConvertToLogical(writing_direction);
  const LogicalRect caret_rect = LocalCaretRectForEmptyElement(
      layout_inline, border_padding, border_padding.InlineSum(), LayoutUnit());
  if (layout_inline.IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveTo(layout_inline);
    if (cursor) {
      PhysicalRect result =
          WritingModeConverter(writing_direction, cursor.Current().Size())
              .ToPhysical(caret_rect);
      result.offset += cursor.Current().OffsetInContainerFragment();
      return result;
    }
  }
  return PhysicalRect(caret_rect.offset.inline_offset,
                      caret_rect.offset.block_offset,
                      caret_rect.size.inline_size, caret_rect.size.block_size);
}

PhysicalRect LocalCaretRectOfBox(const LayoutBox& box, uint32_t caret_offset) {
  // Visible positions at offsets inside containers either a) refer to the
  // positions before/after those containers (tables and select elements) or
  // b) refer to the position inside an empty block.
  // They never refer to children.
  // FIXME: Paint the carets inside empty blocks differently than the carets
  // before/after elements.

  // FIXME: ignoring :first-line, missing good reason to take care of
  const LogicalSize caret_size(BarCaretWidth(box), FontHeightOf(box));

  // FIXME: Border/padding should be added for all elements but this workaround
  // is needed because we use offsets inside an "atomic" element to represent
  // positions before and after the element in deprecated editing offsets.
  const Node* const node = box.GetNode();
  const bool apply_border_padding =
      node && !EditingIgnoresContent(*node) && !IsDisplayInsideTable(node);

  const WritingModeConverter converter(box.Style().GetWritingDirection(),
                                       box.StitchedSize());
  LogicalOffset offset;
  LayoutUnit content_inline_size =
      converter.ToLogical(box.StitchedSize()).inline_size;
  if (apply_border_padding) {
    const BoxStrut border_padding =
        BorderPaddingOf(box).ConvertToLogical(converter.GetWritingDirection());
    offset = border_padding.StartOffset();
    content_inline_size -= border_padding.InlineSum();
  }
  if (caret_offset) {
    offset.inline_offset += content_inline_size - caret_size.inline_size;
  }
  return converter.ToPhysical(LogicalRect(offset, caret_size));
}

PhysicalRect LocalCaretRectOfBlock(const LayoutBlock& block,
                                   uint32_t caret_offset) {
  // Do the normal calculation in most cases.
  const LayoutObject* const first_child = block.FirstChild();
  const bool is_first_child_pseudo_element =
      first_child && first_child->GetNode() && !first_child->NonPseudoNode();
  const Node* const node = block.GetNode();
  // LayoutBlock::IsInlineBoxWrapperActuallyChild().
  const bool is_inline_box_wrapper = block.IsInline() &&
                                     !block.StitchedSize().IsEmpty() && node &&
                                     EditingIgnoresContent(*node);
  if ((first_child && !is_first_child_pseudo_element) ||
      is_inline_box_wrapper) {
    return LocalCaretRectOfBox(block, caret_offset);
  }

  const WritingModeConverter converter(
      {block.Style().GetWritingMode(), TextDirection::kLtr},
      block.StitchedSize());
  return converter.ToPhysical(LocalCaretRectForEmptyElement(
      block,
      BorderPaddingOf(block).ConvertToLogical(converter.GetWritingDirection()),
      converter.ToLogical(block.StitchedSize()).inline_size,
      TextIndentOffset(block)));
}

}  // namespace

LocalCaretRect ComputeLocalCaretRect(
    const InlineCaretPosition& caret_position) {
  const InlineCursor& cursor = caret_position.cursor;
  const LayoutObject* const layout_object = cursor.Current().GetLayoutObject();
  if (caret_position.position_type == InlineCaretPositionType::kAtTextOffset) {
    return {layout_object, ComputeLocalCaretRectAtTextOffset(
                               cursor, caret_position.text_offset)};
  }
  DCHECK(!cursor.Current().IsText());
  return {layout_object,
          ComputeLocalCaretRectByBoxSide(cursor, caret_position.position_type)};
}

PhysicalRect LocalCaretRectOf(const LayoutObject& object,
                              uint32_t caret_offset) {
  if (const auto* const block = DynamicTo<LayoutBlock>(object)) {
    return LocalCaretRectOfBlock(*block, caret_offset);
  }
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return LocalCaretRectOfBox(*box, caret_offset);
  }
  if (const auto* const layout_inline = DynamicTo<LayoutInline>(object)) {
    return LocalCaretRectOfInline(*layout_inline);
  }
  return PhysicalRect();
}

}  // namespace mitto
