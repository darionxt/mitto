// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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

#include "mitto/layout/inline/fragment_item.h"

#include <ostream>
#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/svg/layout_svg_inline_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"

namespace mitto {

SvgFragmentData::SvgFragmentData() = default;

FragmentItem::FragmentItem() = default;

FragmentItem::FragmentItem(const InlineItem& inline_item,
                           fonts::SharedShapeResult shape_result,
                           const TextOffsetRange& text_offset,
                           const PhysicalSize& size,
                           bool is_hidden_due_to_layout)
    : shape_result_(std::move(shape_result)),
      text_offset_(text_offset),
      rect_({PhysicalOffset(), size}),
      layout_object_(inline_item.GetLayoutObject()),
      type_(kText),
      sub_type_(static_cast<unsigned>(inline_item.TextType())),
      style_variant_(static_cast<unsigned>(inline_item.GetStyleVariant())),
      is_hidden_due_to_layout_(is_hidden_due_to_layout),
      text_direction_(static_cast<unsigned>(inline_item.Direction())) {
  static_assert(static_cast<unsigned>(ItemType::kMaxValue) < (1 << 3));
  static_assert(static_cast<unsigned>(TextItemType::kLayoutGenerated) <
                (1 << 3));
#if DCHECK_IS_ON()
  if (shape_result_) {
    DCHECK_EQ(shape_result_->data.StartIndex(), StartOffset());
    DCHECK_EQ(shape_result_->data.EndIndex(), EndOffset());
  }
#endif
  DCHECK_NE(TextType(), TextItemType::kLayoutGenerated);
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const LayoutObject& layout_object,
                           TextItemType text_type,
                           StyleVariant style_variant,
                           TextDirection direction,
                           fonts::SharedShapeResult shape_result,
                           std::u16string text_content,
                           const PhysicalSize& size,
                           bool is_hidden_due_to_layout)
    : shape_result_(std::move(shape_result)),
      generated_text_(std::move(text_content)),
      rect_({PhysicalOffset(), size}),
      layout_object_(&layout_object),
      type_(kGeneratedText),
      sub_type_(static_cast<unsigned>(text_type)),
      style_variant_(static_cast<unsigned>(style_variant)),
      is_hidden_due_to_layout_(is_hidden_due_to_layout),
      text_direction_(static_cast<unsigned>(direction)) {
  DCHECK(layout_object_);
  DCHECK_EQ(TextShapeResult()->StartIndex(), StartOffset());
  DCHECK_EQ(TextShapeResult()->EndIndex(), EndOffset());
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const PhysicalLineBoxFragment& line)
    : fragment_(&line),
      descendants_count_(1),
      rect_({PhysicalOffset(), line.Size()}),
      // Blink's ContainerLayoutObject(): the block that holds the line.
      layout_object_(line.GetSelfOrContainerLayoutObject()),
      type_(kLine),
      sub_type_(static_cast<unsigned>(line.GetLineBoxType())),
      style_variant_(static_cast<unsigned>(line.GetStyleVariant())),
      is_hidden_due_to_layout_(line.IsHiddenDueToLayout()),
      text_direction_(static_cast<unsigned>(line.BaseDirection())) {
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const PhysicalSize& size,
                           const PhysicalLineBoxFragment& base_line)
    : descendants_count_(1),
      rect_({PhysicalOffset(), size}),
      layout_object_(base_line.GetSelfOrContainerLayoutObject()),
      type_(kLine),
      sub_type_(static_cast<unsigned>(LineBoxType::kRubyLineBox)),
      style_variant_(static_cast<unsigned>(base_line.GetStyleVariant())),
      text_direction_(static_cast<unsigned>(base_line.BaseDirection())) {
  DCHECK(!IsFormattingContextRoot());
}

FragmentItem::FragmentItem(const PhysicalBoxFragment& box,
                           TextDirection resolved_direction)
    : fragment_(&box),
      descendants_count_(1),
      rect_({PhysicalOffset(), box.Size()}),
      layout_object_(box.GetLayoutObject()),
      type_(kBox),
      style_variant_(static_cast<unsigned>(box.GetStyleVariant())),
      is_hidden_due_to_layout_(box.IsHiddenDueToLayout()),
      text_direction_(static_cast<unsigned>(resolved_direction)) {
  DCHECK_EQ(IsFormattingContextRoot(), box.IsFormattingContextRoot());
}

// |type_| is left kInvalid until one of the constructors above makes the item.
FragmentItem::FragmentItem(LogicalLineItem&& line_item,
                           WritingMode writing_mode) {
  DCHECK(line_item.CanCreateFragmentItem());

  if (line_item.inline_item) {
    if (!line_item.text_content.empty()) [[unlikely]] {
      *this = FragmentItem(*line_item.inline_item->GetLayoutObject(),
                           line_item.inline_item->TextType(),
                           line_item.inline_item->GetStyleVariant(),
                           line_item.inline_item->Direction(),
                           std::move(line_item.shape_result),
                           std::move(line_item.text_content),
                           ToPhysicalSize(line_item.MarginSize(), writing_mode),
                           line_item.is_hidden_due_to_layout);
      return;
    }

    *this =
        FragmentItem(*line_item.inline_item, std::move(line_item.shape_result),
                     line_item.text_offset,
                     ToPhysicalSize(line_item.MarginSize(), writing_mode),
                     line_item.is_hidden_due_to_layout);
    return;
  }

  if (line_item.layout_result) {
    const auto& box_fragment =
        To<PhysicalBoxFragment>(line_item.layout_result->GetPhysicalFragment());
    *this = FragmentItem(box_fragment, line_item.ResolvedDirection());
    return;
  }

  if (line_item.layout_object) {
    const TextDirection direction = line_item.shape_result->data.Direction();
    *this = FragmentItem(
        *line_item.layout_object, TextItemType::kLayoutGenerated,
        line_item.style_variant, direction, std::move(line_item.shape_result),
        std::move(line_item.text_content),
        ToPhysicalSize(line_item.MarginSize(), writing_mode),
        line_item.is_hidden_due_to_layout);
    return;
  }

  // CanCreateFragmentItem()
  NOTREACHED();
}

FragmentItem::FragmentItem(const FragmentItem&) = default;
FragmentItem::FragmentItem(FragmentItem&&) = default;
FragmentItem& FragmentItem::operator=(const FragmentItem&) = default;
FragmentItem& FragmentItem::operator=(FragmentItem&&) = default;
FragmentItem::~FragmentItem() = default;

bool FragmentItem::IsInlineBox() const {
  if (Type() == kBox) {
    if (const PhysicalBoxFragment* box = BoxFragment()) {
      return box->IsInlineBox();
    }
    NOTREACHED();
  }
  return false;
}

bool FragmentItem::IsAtomicInline() const {
  if (Type() != kBox) {
    return false;
  }
  if (const PhysicalBoxFragment* box = BoxFragment()) {
    return box->IsAtomicInline();
  }
  return false;
}

bool FragmentItem::IsBlockInInline() const {
  switch (Type()) {
    case kBox:
    case kLine:
      if (fragment_) {
        return fragment_->IsBlockInInline();
      }
      return false;
    default:
      return false;
  }
}

bool FragmentItem::IsFloating() const {
  if (const PhysicalBoxFragment* box = BoxFragment()) {
    return box->IsFloating();
  }
  return false;
}

bool FragmentItem::IsEmptyLineBox() const {
  return GetLineBoxType() == LineBoxType::kEmptyLineBox;
}

bool FragmentItem::IsFormattingContextRoot() const {
  const PhysicalBoxFragment* box = BoxFragment();
  return box && box->IsFormattingContextRoot();
}

// Blink's LayoutObject::EffectiveStyle().
const ComputedStyle& FragmentItem::Style() const {
  // The ellipsis is styled according to the line style.
  // https://www.w3.org/TR/css-overflow-3/#ellipsing-details
  if (IsEllipsis()) [[unlikely]] {
    DCHECK(layout_object_->IsInline());
    if (const LayoutObject* block = layout_object_->ContainingBlock()) {
      return block->Style(UsesFirstLineStyle());
    }
  }
  return layout_object_->Style(UsesFirstLineStyle());
}

Node* FragmentItem::GetNode() const {
  return layout_object_->GetNode();
}

WritingMode FragmentItem::GetWritingMode() const {
  return Style().GetWritingMode();
}

void FragmentItem::SetDeltaToNextForSameLayoutObject(uint32_t delta) const {
  DCHECK_NE(Type(), kLine);
  delta_to_next_for_same_layout_object_ = delta;
}

const PhysicalBoxFragment* FragmentItem::BoxFragment() const {
  if (Type() == kBox) {
    return To<PhysicalBoxFragment>(fragment_.Get());
  }
  return nullptr;
}

const PhysicalLineBoxFragment* FragmentItem::LineBoxFragment() const {
  if (Type() == kLine) {
    return To<PhysicalLineBoxFragment>(fragment_.Get());
  }
  return nullptr;
}

const InlineBreakToken* FragmentItem::GetInlineBreakToken() const {
  if (const PhysicalLineBoxFragment* line_box = LineBoxFragment()) {
    return To<InlineBreakToken>(line_box->GetBreakToken());
  }
  DCHECK(IsRubyAnnotationLine());
  return nullptr;
}

const fonts::ShapeResult* FragmentItem::TextShapeResult() const {
  DCHECK(IsText());
  return shape_result_ ? &shape_result_->data : nullptr;
}

TextOffsetRange FragmentItem::TextOffset() const {
  if (Type() == kText) {
    return text_offset_;
  }
  if (Type() == kGeneratedText) {
    return {0, static_cast<uint32_t>(generated_text_.size())};
  }
  NOTREACHED();
}

std::u16string_view FragmentItem::Text(const FragmentItems& items) const {
  if (Type() == kText) {
    return std::u16string_view(items.Text(UsesFirstLineStyle()))
        .substr(text_offset_.start, text_offset_.Length());
  }
  if (Type() == kGeneratedText) {
    return GeneratedText();
  }
  NOTREACHED();
}

bool FragmentItem::IsStyleGeneratedText() const {
  if (Type() == kText) {
    return GetLayoutObject()->IsStyleGenerated();
  }
  return false;
}

bool FragmentItem::IsGeneratedText() const {
  return IsLayoutGeneratedText() || IsStyleGeneratedText();
}

bool FragmentItem::IsListMarker() const {
  return layout_object_ && layout_object_->IsLayoutOutsideListMarker();
}

void FragmentItem::ReplaceBoxFragment(
    const PhysicalBoxFragment& new_fragment) const {
  DCHECK(BoxFragment());
  const_cast<FragmentItem*>(this)->fragment_ = &new_fragment;
}

LayoutObject& FragmentItem::BlockInInline() const {
  DCHECK(IsBlockInInline());
  auto* const block = To<LayoutBlockFlow>(GetLayoutObject())->FirstChild();
  DCHECK(block) << this;
  return *block;
}

void FragmentItem::SetSvgFragmentData(const SvgFragmentData* data,
                                      const PhysicalRect& unscaled_rect,
                                      bool is_hidden) {
  DCHECK_EQ(Type(), kText);
  svg_data_ = data;
  rect_ = unscaled_rect;
  is_hidden_due_to_layout_ = is_hidden;
}

void FragmentItem::SetSvgLineLocalRect(const PhysicalRect& unscaled_rect) {
  DCHECK_EQ(Type(), kLine);
  rect_ = unscaled_rect;
}

std::optional<gfx::RectF> FragmentItem::ComputeInkBounds() const {
  const fonts::ShapeResult* const shape_result = TextShapeResult();
  // A text that waits for its font is not painted.
  if (!shape_result || ScaledFont().GetFont().ShouldSkipDrawing()) {
    return gfx::RectF();
  }
  return shape_result->ComputeInkBounds();
}

bool FragmentItem::LacksInkBounds() const {
  DCHECK(IsSvgText());
  return !ComputeInkBounds();
}

gfx::RectF FragmentItem::ObjectBoundingBox() const {
  DCHECK(IsSvgText());
  const gfx::RectF& scaled_rect = svg_data_->rect;
  gfx::RectF bounds = scaled_rect;
  if (std::optional<gfx::RectF> ink_bounds = ComputeInkBounds()) {
    ink_bounds->Offset(
        0, ScaledFont().GetFont().PrimaryFont().metrics().FloatAscent());
    ink_bounds->Scale(svg_data_->length_adjust_scale, 1);
    // Convert a logical ink_bounds to physical. We don't use
    // WritingModeConverter, which has no ToPhysical() for gfx::RectF.
    switch (GetWritingMode()) {
      case WritingMode::kHorizontalTb:
        break;
      case WritingMode::kVerticalLr:
      case WritingMode::kVerticalRl:
      case WritingMode::kSidewaysRl:
        ink_bounds = gfx::RectF(scaled_rect.width() - ink_bounds->bottom(),
                                ink_bounds->x(), ink_bounds->height(),
                                ink_bounds->width());
        break;
      case WritingMode::kSidewaysLr:
        ink_bounds = gfx::RectF(ink_bounds->y(),
                                scaled_rect.height() - ink_bounds->right(),
                                ink_bounds->height(), ink_bounds->width());
        break;
    }
    ink_bounds->Offset(scaled_rect.OffsetFromOrigin());
    ink_bounds->Union(scaled_rect);
    bounds = *ink_bounds;
  }
  if (HasSvgTransformForBoundingBox()) {
    bounds = BuildSvgTransformForBoundingBox().MapRect(bounds);
  }
  bounds.Scale(1 / SvgScalingFactor());
  return bounds;
}

gfx::QuadF FragmentItem::SvgUnscaledQuad() const {
  DCHECK(IsSvgText());
  gfx::QuadF quad =
      BuildSvgTransformForBoundingBox().MapQuad(gfx::QuadF(svg_data_->rect));
  const float scaling_factor = SvgScalingFactor();
  quad.Scale(1 / scaling_factor, 1 / scaling_factor);
  return quad;
}

// As in Blink, the point comes out in the size of the screen and once more
// larger by it.
PhysicalOffset FragmentItem::MapPointInContainer(
    const PhysicalOffset& point) const {
  if (!HasSvgTransformForBoundingBox()) {
    return point;
  }
  const float scaling_factor = SvgScalingFactor();
  return PhysicalOffset::FromPointFRound(
      gfx::ScalePoint(BuildSvgTransformForBoundingBox().Inverse().MapPoint(
                          gfx::ScalePoint(gfx::PointF(point), scaling_factor)),
                      scaling_factor));
}

float FragmentItem::ScaleInlineOffset(LayoutUnit inline_offset) const {
  return svg_data_ ? inline_offset.ToFloat() * SvgScalingFactor() /
                         svg_data_->length_adjust_scale
                   : inline_offset.ToFloat();
}

bool FragmentItem::InclusiveContains(const gfx::PointF& position) const {
  DCHECK(IsSvgText());
  const gfx::PointF scaled_position =
      gfx::ScalePoint(position, SvgScalingFactor());
  if (!HasSvgTransformForBoundingBox()) {
    return svg_data_->rect.InclusiveContains(scaled_position);
  }
  return BuildSvgTransformForBoundingBox()
      .MapQuad(gfx::QuadF(svg_data_->rect))
      .Contains(scaled_position);
}

// length-adjust * translate(x, y) * rotate() * translate(-x, -y)
//
// (x, y) is the center of the rotation.
AffineTransform FragmentItem::BuildSvgTransformForPaint() const {
  DCHECK(IsSvgText());
  if (svg_data_->in_text_path) {
    if (svg_data_->angle == 0) {
      return BuildSvgTransformForLengthAdjust();
    }
    return BuildSvgTransformForTextPath(BuildSvgTransformForLengthAdjust());
  }
  AffineTransform transform = BuildSvgTransformForBoundingBox();
  const AffineTransform length_adjust = BuildSvgTransformForLengthAdjust();
  if (!length_adjust.IsIdentity()) {
    transform.PostConcat(length_adjust);
  }
  return transform;
}

AffineTransform FragmentItem::BuildSvgTransformForLengthAdjust() const {
  DCHECK(IsSvgText());
  const float scale = svg_data_->length_adjust_scale;
  if (scale == 1) {
    return AffineTransform();
  }
  // Inline offset adjustment is not necessary if this works with textPath
  // rotation.
  const bool with_text_path_transform =
      svg_data_->in_text_path && svg_data_->angle != 0;
  // We'd like to scale only inline-size without moving inline position.
  if (IsHorizontal()) {
    const float x = svg_data_->rect.x();
    return AffineTransform(scale, 0, 0, 1,
                           with_text_path_transform ? 0 : x - scale * x, 0);
  }
  // The rect is a physical bounding rectangle including lengthAdjust scaling.
  // So all vertical writing modes including sideways-lr need the same
  // transform.
  const float y = svg_data_->rect.y();
  return AffineTransform(1, 0, 0, scale, 0,
                         with_text_path_transform ? 0 : y - scale * y);
}

AffineTransform FragmentItem::BuildSvgTransformForTextPath(
    const AffineTransform& length_adjust) const {
  DCHECK(IsSvgText());
  DCHECK(svg_data_->in_text_path);
  DCHECK_NE(svg_data_->angle, 0);

  AffineTransform transform;
  transform.Rotate(svg_data_->angle);

  // https://svgwg.org/svg2-draft/text.html#TextpathLayoutRules
  // The rotation should be about the center of the baseline.
  const fonts::FontMetrics& metrics =
      ScaledFont().GetFont().PrimaryFont().metrics();
  const FontBaseline font_baseline = Style().GetFontBaseline();
  // |x| in the horizontal writing-mode and |y| in the vertical writing-mode
  // point the center of the baseline.  See |SvgTextLayoutAlgorithm::
  // PositionOnPath()|.
  float x = svg_data_->rect.x();
  float y = svg_data_->rect.y();
  switch (GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      y += metrics.FixedAscent(font_baseline).ToFloat();
      transform.Translate(-svg_data_->rect.width() / 2,
                          svg_data_->baseline_shift);
      break;
    case WritingMode::kVerticalLr:
    case WritingMode::kVerticalRl:
    case WritingMode::kSidewaysRl:
      x += metrics.FixedDescent(font_baseline).ToFloat();
      transform.Translate(svg_data_->baseline_shift,
                          -svg_data_->rect.height() / 2);
      break;
    case WritingMode::kSidewaysLr:
      x += metrics.FixedAscent(font_baseline).ToFloat();
      y = svg_data_->rect.bottom();
      transform.Translate(-svg_data_->baseline_shift,
                          svg_data_->rect.height() / 2);
      break;
  }
  transform.PreConcat(length_adjust);
  transform.SetE(transform.E() + x);
  transform.SetF(transform.F() + y);
  transform.Translate(-x, -y);
  return transform;
}

AffineTransform FragmentItem::BuildSvgTransformForBoundingBox() const {
  DCHECK(IsSvgText());
  AffineTransform transform;
  if (!HasSvgTransformForBoundingBox()) {
    return transform;
  }
  if (svg_data_->in_text_path) {
    return BuildSvgTransformForTextPath(transform);
  }
  transform.Rotate(svg_data_->angle);
  // https://svgwg.org/svg2-draft/text.html#TextElementRotateAttribute
  // > The supplemental rotation, in degrees, about the current text position
  //
  // Blink turns it around the left edge of the baseline, whatever the writing
  // mode and the direction are.
  const float ascent =
      ScaledFont().GetFont().PrimaryFont().metrics().FixedAscent().ToFloat();
  const float x = svg_data_->rect.x();
  const float y = svg_data_->rect.y() + ascent;
  transform.SetE(transform.E() + x);
  transform.SetF(transform.F() + y);
  transform.Translate(-x, -y);
  return transform;
}

float FragmentItem::SvgScalingFactor() const {
  const auto* const svg_text =
      DynamicTo<LayoutSVGInlineText>(GetLayoutObject());
  const float scaling_factor = svg_text ? svg_text->ScalingFactor() : 1;
  DCHECK_GT(scaling_factor, 0);
  return scaling_factor;
}

const StyleFont& FragmentItem::ScaledFont() const {
  const auto* const svg_text =
      DynamicTo<LayoutSVGInlineText>(GetLayoutObject());
  return svg_text ? svg_text->ScaledFont() : *Style().GetFont();
}

LayoutUnit FragmentItem::FlowControlInlineSize() const {
  if (svg_data_) {
    return LayoutUnit(IsHorizontal() ? svg_data_->rect.width()
                                     : svg_data_->rect.height());
  }
  return IsHorizontal() ? Size().width : Size().height;
}

LayoutUnit FragmentItem::CaretInlinePositionForOffset(std::u16string_view text,
                                                      unsigned offset) const {
  DCHECK_GE(offset, StartOffset());
  DCHECK_LE(offset, EndOffset());
  DCHECK_EQ(text.length(), TextLength());

  offset -= StartOffset();
  if (const fonts::ShapeResult* shape_result = TextShapeResult()) {
    return LayoutUnit::FromFloatRound(shape_result->CaretPositionForOffset(
        offset, text, fonts::AdjustMidCluster::kToEnd));
  }

  // This fragment is a flow control because otherwise ShapeResult exists.
  DCHECK(IsFlowControl());
  DCHECK_EQ(1u, text.length());
  if (!offset) {
    return LayoutUnit();
  }
  if (IsRtl(Style().Direction())) [[unlikely]] {
    return LayoutUnit();
  }
  return FlowControlInlineSize();
}

std::pair<LayoutUnit, LayoutUnit> FragmentItem::LineLeftAndRightForOffsets(
    std::u16string_view text,
    unsigned start_offset,
    unsigned end_offset) const {
  DCHECK_LE(start_offset, EndOffset());
  DCHECK_GE(start_offset, StartOffset());
  DCHECK_GE(end_offset, StartOffset());
  DCHECK_LE(end_offset, EndOffset());
  DCHECK_EQ(text.length(), TextLength());

  start_offset -= StartOffset();
  end_offset -= StartOffset();

  LayoutUnit start_position;
  LayoutUnit end_position;
  if (const fonts::ShapeResult* shape_result = TextShapeResult()) {
    const float unrounded_start_position = shape_result->CaretPositionForOffset(
        start_offset, text, fonts::AdjustMidCluster::kToStart);
    const float unrounded_end_position = shape_result->CaretPositionForOffset(
        end_offset, text, fonts::AdjustMidCluster::kToEnd);
    const auto rounded_positions = LayoutUnit::FromFloatEncompassRound(
        unrounded_start_position, unrounded_end_position);
    start_position = rounded_positions.first;
    end_position = rounded_positions.second;
  } else {
    // This fragment is a flow control because otherwise ShapeResult exists.
    DCHECK(IsFlowControl());
    DCHECK_EQ(1u, text.length());
    if (!start_offset) {
      start_position = LayoutUnit();
    } else if (IsRtl(Style().Direction())) [[unlikely]] {
      start_position = LayoutUnit();
    } else {
      start_position = FlowControlInlineSize();
    }

    if (!end_offset) {
      end_position = LayoutUnit();
    } else if (IsRtl(Style().Direction())) [[unlikely]] {
      end_position = LayoutUnit();
    } else {
      end_position = FlowControlInlineSize();
    }
  }

  // Swap positions if RTL.
  if (start_position > end_position) [[unlikely]] {
    return std::make_pair(end_position, start_position);
  }
  return std::make_pair(start_position, end_position);
}

PhysicalRect FragmentItem::LocalRect(std::u16string_view text,
                                     unsigned start_offset,
                                     unsigned end_offset) const {
  LayoutUnit width = Size().width;
  LayoutUnit height = Size().height;
  if (svg_data_) {
    // As wide as the ShapeResult has it.
    const float scale = svg_data_->length_adjust_scale;
    const gfx::SizeF& size = svg_data_->rect.size();
    if (IsHorizontal()) {
      width = LayoutUnit(size.width() / scale);
      height = LayoutUnit(size.height());
    } else {
      width = LayoutUnit(size.width());
      height = LayoutUnit(size.height() / scale);
    }
  }
  if (start_offset == StartOffset() && end_offset == EndOffset()) {
    return {LayoutUnit(), LayoutUnit(), width, height};
  }
  const auto [start_position, end_position] =
      LineLeftAndRightForOffsets(text, start_offset, end_offset);
  const LayoutUnit inline_size = end_position - start_position;
  switch (GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      return {start_position, LayoutUnit(), inline_size, height};
    case WritingMode::kVerticalRl:
    case WritingMode::kVerticalLr:
    case WritingMode::kSidewaysRl:
      return {LayoutUnit(), start_position, width, inline_size};
    case WritingMode::kSidewaysLr:
      return {LayoutUnit(), height - end_position, width, inline_size};
  }
  NOTREACHED();
}

TextDirection FragmentItem::BaseDirection() const {
  DCHECK_EQ(Type(), kLine);
  return static_cast<TextDirection>(text_direction_);
}

TextDirection FragmentItem::ResolvedDirection() const {
  DCHECK(IsText() || IsAtomicInline());
  return static_cast<TextDirection>(text_direction_);
}

void FragmentItem::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(svg_data_);
  visitor->Trace(fragment_);
  visitor->Trace(layout_object_);
}

std::ostream& operator<<(std::ostream& ostream, const FragmentItem& item) {
  ostream << "{";
  switch (item.Type()) {
    case FragmentItem::kInvalid:
      NOTREACHED() << "Invalid FragmentItem";
    case FragmentItem::kText:
      ostream << "Text " << item.StartOffset() << "-" << item.EndOffset() << " "
              << (IsLtr(item.ResolvedDirection()) ? "LTR" : "RTL");
      break;
    case FragmentItem::kGeneratedText:
      ostream << "GeneratedText \"" << base::UTF16ToUTF8(item.GeneratedText())
              << "\"";
      break;
    case FragmentItem::kLine:
      ostream << "Line #descendants=" << item.DescendantsCount() << " "
              << (IsLtr(item.BaseDirection()) ? "LTR" : "RTL");
      break;
    case FragmentItem::kBox:
      ostream << "Box #descendants=" << item.DescendantsCount();
      if (item.IsAtomicInline()) {
        ostream << " AtomicInline"
                << (IsLtr(item.ResolvedDirection()) ? "LTR" : "RTL");
      }
      break;
  }
  ostream << " ";
  switch (item.GetStyleVariant()) {
    case StyleVariant::kStandard:
      ostream << "Standard";
      break;
    case StyleVariant::kFirstLine:
      ostream << "FirstLine";
      break;
    case StyleVariant::kStandardEllipsis:
      ostream << "StandardEllipsis";
      break;
    case StyleVariant::kFirstLineEllipsis:
      ostream << "FirstLineEllipsis";
      break;
  }
  return ostream << "}";
}

std::ostream& operator<<(std::ostream& ostream, const FragmentItem* item) {
  if (!item) {
    return ostream << "<null>";
  }
  return ostream << *item;
}

}  // namespace mitto
