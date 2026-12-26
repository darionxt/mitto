// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_query.cc

#include "mitto/layout/svg/svg_text_query.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/fonts/canvas_rotation_in_vertical.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_font.h"
#include "mitto/style/writing_direction_mode.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// Returns true if `offset` points into the middle of a surrogate pair, i.e.
// between a leading and a trailing surrogate.
bool IsInsideSurrogatePair(std::u16string_view text, uint32_t offset) {
  return offset != 0 && offset < text.size() && U16_IS_TRAIL(text[offset]) &&
         U16_IS_LEAD(text[offset - 1]);
}

uint32_t AdjustCodeUnitStartOffset(std::u16string_view text, uint32_t offset) {
  return IsInsideSurrogatePair(text, offset) ? offset - 1 : offset;
}

uint32_t AdjustCodeUnitEndOffset(std::u16string_view text, uint32_t offset) {
  return IsInsideSurrogatePair(text, offset) ? offset + 1 : offset;
}

// The texts of a query's box. They are part of the layout, which nothing
// changes while a query runs.
struct TextItems {
  CPPGC_STACK_ALLOCATED();

 public:
  std::u16string_view TextOf(const FragmentItem& item) const {
    return item.Text(*items);
  }

  std::vector<const FragmentItem*> list;
  const FragmentItems* items = nullptr;
};

TextItems TextItemsInVisualOrder(const LayoutObject& query_root) {
  TextItems result;
  if (query_root.IsSVGText()) {
    const auto& box = To<LayoutBox>(query_root);
    DCHECK_LE(box.PhysicalFragmentCount(), 1u);
    if (!box.PhysicalFragmentCount()) {
      return result;
    }
    result.items = box.GetPhysicalFragment(0)->Items();
    if (!result.items) {
      return result;
    }
    for (const FragmentItem& item : result.items->Items()) {
      if (item.IsSvgText()) {
        result.list.push_back(&item);
      }
    }
    return result;
  }
  DCHECK(query_root.IsInInlineFormattingContext());
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(query_root);
  if (!cursor) {
    return result;
  }
  result.items = &cursor.Items();
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    const FragmentItem& item = *cursor.CurrentItem();
    if (item.IsSvgText()) {
      result.list.push_back(&item);
      continue;
    }
    for (InlineCursor descendants = cursor.CursorForDescendants(); descendants;
         descendants.MoveToNext()) {
      if (descendants.CurrentItem()->IsSvgText()) {
        result.list.push_back(descendants.CurrentItem());
      }
    }
  }
  return result;
}

void SortInLogicalOrder(TextItems& items) {
  std::ranges::sort(items.list,
                    [](const FragmentItem* a, const FragmentItem* b) {
                      return a->StartOffset() < b->StartOffset();
                    });
}

TextItems TextItemsInLogicalOrder(const LayoutObject& query_root) {
  TextItems result = TextItemsInVisualOrder(query_root);
  SortInLogicalOrder(result);
  return result;
}

// A character, or the pair that it is a half of: the item it is in, that item's
// text, and where in the block's text it starts and ends.
struct CharacterInItem {
  CPPGC_STACK_ALLOCATED();

 public:
  // The character's rect in the block, in the scaled size and before what the
  // item's transform does to it. Empty if it is not drawn.
  gfx::RectF ScaledRect() const {
    if (item->IsHiddenDueToLayout()) {
      return gfx::RectF();
    }
    gfx::RectF rect(item->LocalRect(item_text, start_offset, end_offset));
    rect.Offset(item->GetSvgFragmentData()->rect.OffsetFromOrigin());
    return rect;
  }

  const FragmentItem* item = nullptr;
  std::u16string_view item_text;
  uint32_t start_offset = 0;
  uint32_t end_offset = 0;
};

CharacterInItem FindCharacter(const LayoutObject& query_root, uint32_t index) {
  const TextItems items = TextItemsInLogicalOrder(query_root);
  uint32_t character_index = 0;
  for (const FragmentItem* const item : items.list) {
    const std::u16string_view text = items.TextOf(*item);
    if (index - character_index >= text.size()) {
      character_index += static_cast<uint32_t>(text.size());
      continue;
    }
    const uint32_t start =
        AdjustCodeUnitStartOffset(text, index - character_index);
    return {item, text, item->StartOffset() + start,
            item->StartOffset() + AdjustCodeUnitEndOffset(text, start + 1)};
  }
  // The callers check the index.
  NOTREACHED();
}

float InlineSize(const FragmentItem& item,
                 std::u16string_view item_text,
                 uint32_t start_code_unit_offset,
                 uint32_t end_code_unit_offset) {
  const PhysicalRect rect = item.LocalRect(
      item_text,
      item.StartOffset() +
          AdjustCodeUnitStartOffset(item_text, start_code_unit_offset),
      item.StartOffset() +
          AdjustCodeUnitEndOffset(item_text, end_code_unit_offset));
  return (item.IsHorizontal() ? rect.Width() : rect.Height()).ToFloat() *
         item.GetSvgFragmentData()->length_adjust_scale /
         item.SvgScalingFactor();
}

enum class QueryPosition { kStart, kEnd };

gfx::PointF StartOrEndPosition(const LayoutObject& query_root,
                               uint32_t index,
                               QueryPosition position) {
  const CharacterInItem character = FindCharacter(query_root, index);
  const FragmentItem& item = *character.item;
  if (item.IsHiddenDueToLayout()) {
    return gfx::PointF();
  }
  const gfx::RectF rect = character.ScaledRect();
  const float ascent = item.ScaledFont()
                           .GetFont()
                           .PrimaryFont()
                           .metrics()
                           .FixedAscent(item.Style().GetFontBaseline())
                           .ToFloat();
  const bool is_reversed =
      IsLtr(item.ResolvedDirection()) != (position == QueryPosition::kStart);
  gfx::PointF point;
  switch (item.GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      point = is_reversed ? rect.top_right() : rect.origin();
      point.Offset(0, ascent);
      break;
    case WritingMode::kVerticalLr:
    case WritingMode::kVerticalRl:
    case WritingMode::kSidewaysRl:
      point = is_reversed ? rect.bottom_right() : rect.top_right();
      point.Offset(-ascent, 0);
      break;
    case WritingMode::kSidewaysLr:
      point = is_reversed ? rect.origin() : rect.bottom_left();
      point.Offset(ascent, 0);
      break;
  }
  point = item.BuildSvgTransformForPaint().MapPoint(point);
  const float scale = 1 / item.SvgScalingFactor();
  point.Scale(scale, scale);
  return point;
}

// How the glyph that stands for the character is turned in vertical text.
fonts::CanvasRotationInVertical CanvasRotationOf(
    const CharacterInItem& character) {
  for (const fonts::ShapedRun& run :
       character.item->TextShapeResult()->runs()) {
    if (character.start_offset - run.start < run.length) {
      return run.CanvasRotation();
    }
  }
  return fonts::CanvasRotationInVertical::kRegular;
}

}  // namespace

uint32_t SvgTextQuery::NumberOfCharacters() const {
  const TextItems items = TextItemsInVisualOrder(query_root_);
  uint32_t count = 0;
  for (const FragmentItem* const item : items.list) {
    count += static_cast<uint32_t>(items.TextOf(*item).size());
  }
  return count;
}

float SvgTextQuery::SubStringLength(uint32_t start_index,
                                    uint32_t length) const {
  if (length == 0) {
    return 0;
  }
  const TextItems items = TextItemsInLogicalOrder(query_root_);
  float total_length = 0;
  // Starting addressable code unit index for the current FragmentItem.
  uint32_t character_index = 0;
  const uint32_t end_index = start_index + length;
  for (const FragmentItem* const item : items.list) {
    if (end_index <= character_index) {
      break;
    }
    const std::u16string_view text = items.TextOf(*item);
    const uint32_t next_character_index =
        character_index + static_cast<uint32_t>(text.size());
    if ((character_index <= start_index &&
         start_index < next_character_index) ||
        (character_index < end_index && end_index <= next_character_index) ||
        (start_index < character_index && next_character_index < end_index)) {
      total_length += InlineSize(
          *item, text,
          start_index < character_index ? 0 : start_index - character_index,
          std::min(end_index, next_character_index) - character_index);
    }
    character_index = next_character_index;
  }
  return total_length;
}

gfx::PointF SvgTextQuery::StartPositionOfCharacter(uint32_t index) const {
  return StartOrEndPosition(query_root_, index, QueryPosition::kStart);
}

gfx::PointF SvgTextQuery::EndPositionOfCharacter(uint32_t index) const {
  return StartOrEndPosition(query_root_, index, QueryPosition::kEnd);
}

gfx::RectF SvgTextQuery::ExtentOfCharacter(uint32_t index) const {
  const CharacterInItem character = FindCharacter(query_root_, index);
  if (character.item->IsHiddenDueToLayout()) {
    return gfx::RectF();
  }
  gfx::RectF rect = character.item->BuildSvgTransformForPaint().MapRect(
      character.ScaledRect());
  rect.Scale(1 / character.item->SvgScalingFactor());
  return rect;
}

float SvgTextQuery::RotationOfCharacter(uint32_t index) const {
  const CharacterInItem character = FindCharacter(query_root_, index);
  const FragmentItem& item = *character.item;
  if (item.IsHiddenDueToLayout()) {
    return 0;
  }
  const float rotation = item.GetSvgFragmentData()->angle;
  switch (item.Style().GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      return rotation;
    case WritingMode::kSidewaysRl:
      return rotation + 90;
    case WritingMode::kSidewaysLr:
      return rotation - 90;
    case WritingMode::kVerticalRl:
    case WritingMode::kVerticalLr:
      break;
  }
  const ETextOrientation orientation = item.Style().GetTextOrientation();
  if (orientation == ETextOrientation::kUpright) {
    return rotation;
  }
  if (orientation == ETextOrientation::kSideways) {
    return rotation + 90;
  }
  DCHECK(orientation == ETextOrientation::kMixed);
  return fonts::IsCanvasRotationInVerticalUpright(CanvasRotationOf(character))
             ? rotation
             : rotation + 90;
}

// https://svgwg.org/svg2-draft/text.html#__svg__SVGTextContentElement__getCharNumAtPosition
int SvgTextQuery::CharacterNumberAtPosition(const gfx::PointF& position) const {
  // The specification says we should do hit-testing in logical order.
  // However, this does it in visual order in order to match to the legacy SVG
  // <text> behavior.
  TextItems items = TextItemsInVisualOrder(query_root_);
  const auto hit =
      std::ranges::find_if(items.list, [&position](const FragmentItem* item) {
        return !item->IsHiddenDueToLayout() &&
               item->InclusiveContains(position);
      });
  if (hit == items.list.end()) {
    return -1;
  }
  const FragmentItem& hit_item = **hit;

  // Count code units before |hit_item|.
  SortInLogicalOrder(items);
  uint32_t code_units_before = 0;
  for (const FragmentItem* const item : items.list) {
    if (item == &hit_item) {
      break;
    }
    code_units_before += static_cast<uint32_t>(items.TextOf(*item).size());
  }

  const PhysicalOffset transformed_point =
      hit_item.MapPointInContainer(PhysicalOffset::FromPointFRound(position)) -
      hit_item.OffsetInContainerFragment();
  // TextOffsetForPoint() is not suitable here because it returns an offset for
  // the nearest glyph edge.
  const LayoutUnit inline_offset =
      WritingModeConverter({hit_item.GetWritingMode(), TextDirection::kLtr},
                           hit_item.Size())
          .ToLogical(transformed_point, PhysicalSize())
          .inline_offset;
  return static_cast<int>(code_units_before +
                          hit_item.TextShapeResult()->OffsetForPosition(
                              hit_item.ScaleInlineOffset(inline_offset)));
}

}  // namespace mitto
