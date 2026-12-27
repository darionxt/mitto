// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// Copyright (c) 2013, Opera Software ASA. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Opera Software ASA nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/layout/ink_overflow.cc
// Upstream: third_party/blink/renderer/core/layout/ink_overflow.h
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_content_container.cc
// Upstream: third_party/blink/renderer/core/paint/box_reflection_utils.cc
// Upstream: third_party/blink/renderer/core/paint/outline_painter.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
// Upstream: third_party/blink/renderer/core/style/border_image_length_box.h
// Upstream: third_party/blink/renderer/platform/graphics/box_reflection.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/effect_paint_property_node.cc
// Upstream: ui/native_theme/native_theme.cc

#include "mitto/layout/ink_overflow.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/clamped_math.h"
#include "mitto/css/css_value_id.h"
#include "mitto/fonts/font.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/infinite_int_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/layout/outline_rects.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/layout/svg/layout_svg_container.h"
#include "mitto/layout/svg/layout_svg_foreign_object.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/svg_content_container.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_markers.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_paint_types.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"

namespace mitto {

namespace {

bool HasOverflow(const PhysicalRect& rect, const PhysicalSize& size) {
  if (rect.IsEmpty()) {
    return false;
  }
  return rect.X() < 0 || rect.Y() < 0 || rect.Right() > size.width ||
         rect.Bottom() > size.height;
}

// What InkOverflow::SetSingle() keeps of `rect`: with the box itself, or
// nothing if it is all in there.
PhysicalRect Kept(const PhysicalRect& rect, const PhysicalSize& size) {
  return HasOverflow(rect, size)
             ? UnionRect(rect, PhysicalRect(PhysicalOffset(), size))
             : PhysicalRect();
}

bool HasOutset(const NinePieceImage& image) {
  // BorderImageLengthBox::NonZero().
  const auto is_zero = [](const NinePieceImage::Side& side) {
    return NinePieceImage::ComputeOutset(side, /*border_width=*/1) == 0;
  };
  const NinePieceImage::Sides& outset = image.Outset();
  return image.GetImage() && !(is_zero(outset.top) && is_zero(outset.right) &&
                               is_zero(outset.bottom) && is_zero(outset.left));
}

// ComputedStyle::ImageOutsets().
PhysicalBoxStrut ImageOutsets(const ComputedStyle& style,
                              const NinePieceImage& image) {
  const NinePieceImage::Sides& outset = image.Outset();
  return {
      NinePieceImage::ComputeOutset(outset.top, style.BorderTopWidth()),
      NinePieceImage::ComputeOutset(outset.right, style.BorderRightWidth()),
      NinePieceImage::ComputeOutset(outset.bottom, style.BorderBottomWidth()),
      NinePieceImage::ComputeOutset(outset.left, style.BorderLeftWidth())};
}

// ComputedStyle::BoxDecorationOutsets().
PhysicalBoxStrut BoxDecorationOutsets(const ComputedStyle& style) {
  PhysicalBoxStrut outsets;
  if (const ShadowList* const box_shadow = style.BoxShadow()) {
    outsets =
        PhysicalBoxStrut::Enclosing(box_shadow->RectOutsetsIncludingOriginal());
  }
  if (HasOutset(style.BorderImage())) {
    outsets.Unite(ImageOutsets(style, style.BorderImage()));
  }
  if (HasOutset(style.MaskBoxImage())) {
    outsets.Unite(ImageOutsets(style, style.MaskBoxImage()));
  }
  return outsets;
}

// ui::NativeTheme::AdjustBorderWidthByZoom().
float AdjustBorderWidthByZoom(float border_width, float zoom_level) {
  return std::max(std::floor(border_width * zoom_level), 1.0f);
}

// OutlinePainter::OutlineOutsetExtent().
LayoutUnit OutlineOutsetExtent(const ComputedStyle& style) {
  if (!style.HasOutline()) {
    return LayoutUnit();
  }
  if (!style.OutlineStyleIsAuto()) {
    return LayoutUnit(
        base::ClampAdd(style.OutlineWidth(), style.OutlineOffset())
            .Max(0)
            .RawValue());
  }
  // Unlike normal outlines (whole width is outside of the offset), focus rings
  // are drawn with only part of it outside of the offset.
  const float zoom = style.EffectiveZoom();
  // How much space the focus ring would like to take from the actual border.
  const float max_inside_border_width = AdjustBorderWidthByZoom(1.0f, zoom);
  int offset = style.OutlineOffset();
  // Focus ring is dependent on whether the border is large enough to have an
  // inset outline. Use the smallest border edge for that test.
  const float min_border_width =
      std::min({style.BorderTopWidth(), style.BorderBottomWidth(),
                style.BorderLeftWidth(), style.BorderRightWidth()});
  if (min_border_width >= max_inside_border_width) {
    offset -= max_inside_border_width;
  }
  // Draw focus ring with thickness in proportion to the zoom level, but never
  // so narrow that it becomes invisible.
  constexpr float kWidth = 3.0f;
  const float stroke_width =
      zoom >= 1.0f ? AdjustBorderWidthByZoom(kWidth, zoom) : kWidth;
  return LayoutUnit(offset + std::ceil(stroke_width / 3.f) * 2);
}

// InkOverflow::ExpandForShadowOverflow().
void ExpandForShadowOverflow(LogicalRect& ink_overflow,
                             const ShadowList& text_shadow,
                             WritingMode writing_mode) {
  const LineBoxStrut outsets =
      PhysicalBoxStrut::Enclosing(text_shadow.RectOutsetsIncludingOriginal())
          .ConvertToLineLogical({writing_mode, TextDirection::kLtr});
  ink_overflow.ExpandEdges(outsets.line_over.ClampNegativeToZero(),
                           outsets.inline_end.ClampNegativeToZero(),
                           outsets.line_under.ClampNegativeToZero(),
                           outsets.inline_start.ClampNegativeToZero());
}

// InkOverflow::ComputeEmphasisMarkOverflow().
void ExpandForEmphasisMark(LogicalRect& ink_overflow,
                           const ComputedStyle& style,
                           LayoutUnit logical_height) {
  const FontHeight outsets = InlineBoxState::ComputeEmphasisMarkOutsets(style);
  if (style.GetTextEmphasisLineLogicalSide() == LineLogicalSide::kOver) {
    ink_overflow.ShiftBlockStartEdgeTo(
        std::min(ink_overflow.offset.block_offset, -outsets.ascent));
  } else {
    ink_overflow.ShiftBlockEndEdgeTo(std::max(
        ink_overflow.BlockEndOffset(), logical_height + outsets.descent));
  }
}

// InkOverflow::ComputeTextInkOverflow(), of `item`, a text whose size is
// `size`, in the coordinates of the item, without its decoration lines.
PhysicalRect ComputeTextInkOverflow(const FragmentItem& item,
                                    const PhysicalSize& size) {
  const PhysicalRect local_rect(PhysicalOffset(), size);
  if (!item.TextShapeResult()) {
    return local_rect;
  }
  const ComputedStyle& style = item.Style();
  const WritingMode writing_mode = style.GetWritingMode();
  const WritingModeConverter converter({writing_mode, TextDirection::kLtr},
                                       size);
  // Glyph bounds is in logical coordinate, origin at the alphabetic baseline.
  // A font of the Machine does not tell them, so that such a text counts as
  // what it takes up in its line.
  LogicalRect ink_overflow = converter.ToLogical(local_rect);
  if (const std::optional<gfx::RectF> bounds = item.ComputeInkBounds()) {
    ink_overflow = LogicalRect::EnclosingRect(*bounds);
    // Make the origin at the logical top of this fragment.
    ink_overflow.offset.block_offset +=
        item.ScaledFont().GetFont().PrimaryFont().metrics().FixedAscent();
  }

  if (const float stroke_width = style.TextStrokeWidth()) {
    ink_overflow.Inflate(LayoutUnit::FromFloatCeil(stroke_width / 2.0f));
  }
  if (style.GetTextEmphasisMark() != TextEmphasisMark::kNone) {
    ExpandForEmphasisMark(
        ink_overflow, style,
        style.IsHorizontalWritingMode() ? size.height : size.width);
  }
  if (const ShadowList* const text_shadow = style.TextShadow()) {
    ExpandForShadowOverflow(ink_overflow, *text_shadow, writing_mode);
  }

  // Uniting the frame rect ensures that non-ink spaces such side bearings, or
  // even space characters, are included in the visual rect for decorations.
  const PhysicalRect local_ink_overflow = converter.ToPhysical(ink_overflow);
  return HasOverflow(local_ink_overflow, size)
             ? UnionRect(local_ink_overflow, local_rect)
             : local_rect;
}

// InkOverflow::SetTextInkOverflow().
PhysicalRect ComputeHtmlTextInkOverflow(const FragmentItem& item) {
  PhysicalRect ink_overflow = ComputeTextInkOverflow(item, item.Size());
  if (ink_overflow != item.LocalRect()) {
    ink_overflow.ExpandEdgesToPixelBoundaries();
  }
  return ink_overflow;
}

// InkOverflow::SetSvgTextInkOverflow().
PhysicalRect ComputeSvgTextInkOverflow(const FragmentItem& item) {
  const SvgFragmentData& data = *item.GetSvgFragmentData();
  const gfx::RectF& rect = data.rect;
  const float scaling_factor = item.SvgScalingFactor();
  const AffineTransform transform = item.BuildSvgTransformForBoundingBox();
  const bool is_horizontal = item.Style().IsHorizontalWritingMode();
  // Unapply length_adjust_scale because the size argument is compared with the
  // bounds of the glyphs.
  const PhysicalSize item_size =
      is_horizontal
          ? PhysicalSize(LayoutUnit(rect.width() / data.length_adjust_scale),
                         LayoutUnit(rect.height()))
          : PhysicalSize(LayoutUnit(rect.width()),
                         LayoutUnit(rect.height() / data.length_adjust_scale));
  PhysicalRect ink_overflow = ComputeTextInkOverflow(item, item_size);
  // Apply length_adjust_scale before applying AffineTransform.
  if (is_horizontal) {
    ink_overflow.SetX(LayoutUnit(ink_overflow.X() * data.length_adjust_scale));
    ink_overflow.SetWidth(
        LayoutUnit(ink_overflow.Width() * data.length_adjust_scale));
  } else {
    ink_overflow.SetY(LayoutUnit(ink_overflow.Y() * data.length_adjust_scale));
    ink_overflow.SetHeight(
        LayoutUnit(ink_overflow.Height() * data.length_adjust_scale));
  }
  if (scaling_factor != 1.0f || !transform.IsIdentity()) {
    gfx::RectF transformed_rect(ink_overflow);
    transformed_rect.Offset(rect.x(), rect.y());
    transformed_rect = transform.MapRect(transformed_rect);
    transformed_rect.Offset(-rect.x(), -rect.y());
    transformed_rect.Scale(1 / scaling_factor);
    ink_overflow = PhysicalRect::EnclosingRect(transformed_rect);
    ink_overflow.ExpandEdgesToPixelBoundaries();
  }
  return ink_overflow;
}

// FragmentItem::HasSelfPaintingLayer() and that of PhysicalFragment.
bool HasLayerThatPaintsItself(const PhysicalBoxFragment* fragment) {
  return fragment && fragment->IsCSSBox() &&
         HasSelfPaintingLayer(*fragment->GetLayoutObject());
}

// PhysicalBoxFragment::InkOverflowRect() and LayoutBox::VisualOverflowRect(),
// where `box` is null for what no box clips, such as an inline one. A fragment
// of a box clips at its own edges, on the sides that it has.
PhysicalRect ClipContents(const PhysicalRect& self,
                          const PhysicalRect& contents,
                          const ComputedStyle& style,
                          const LayoutBox* box,
                          const PhysicalBoxFragment* fragment) {
  if (style.HasMask()) {
    return self;
  }
  const OverflowClipAxes clip_axes =
      box ? box->GetOverflowClipAxes() : kNoOverflowClip;
  if (clip_axes == kOverflowClipBothAxis) {
    if (box->ShouldApplyOverflowClipMargin() && !contents.IsEmpty()) {
      PhysicalRect result;
      if (fragment) {
        result = fragment->LocalRect();
        result.Expand(fragment->OverflowClipMarginOutsets());
      } else {
        result = OverflowClipRect(*box);
      }
      result.Intersect(contents);
      result.Unite(self);
      return result;
    }
    return self;
  }
  PhysicalRect result = UnionRect(contents, self);
  // ApplyOverflowClip().
  if (clip_axes & kOverflowClipX) {
    result.SetX(self.X());
    result.SetWidth(self.Width());
  }
  if (clip_axes & kOverflowClipY) {
    result.SetY(self.Y());
    result.SetHeight(self.Height());
  }
  return result;
}

// BoxReflection::MapRect(), of the one that BoxReflectionForPaintLayer() makes.
gfx::RectF Reflect(const LayoutBox& box, const gfx::RectF& rect) {
  const StyleReflection& reflection = *box.Style().BoxReflect();
  const gfx::Size size =
      ToPixelSnappedRect(PhysicalRect(PhysicalOffset(), box.StitchedSize()))
          .size();
  const auto offset_in = [&](int extent) {
    return FloatValueForLength(reflection.Offset(), extent);
  };
  gfx::RectF reflected = rect;
  switch (reflection.Direction()) {
    case CssValueId::kAbove:
      reflected.set_y(-offset_in(size.height()) - rect.bottom());
      break;
    case CssValueId::kBelow:
      reflected.set_y(2 * size.height() + offset_in(size.height()) -
                      rect.bottom());
      break;
    case CssValueId::kLeft:
      reflected.set_x(-offset_in(size.width()) - rect.right());
      break;
    default:
      DCHECK_EQ(reflection.Direction(), CssValueId::kRight);
      reflected.set_x(2 * size.width() + offset_in(size.width()) -
                      rect.right());
      break;
  }
  return gfx::UnionRects(rect, reflected);
}

gfx::RectF VisualOverflowRectOfChildren(const LayoutObject& container);

// ComputeVisualOverflowRectIncludingFilters(), of a box in an svg.
gfx::RectF VisualOverflowRectInSvg(const LayoutObject& object) {
  gfx::RectF bounds;
  if (IsA<LayoutSVGContainer>(object)) {
    bounds = VisualOverflowRectOfChildren(object);
  } else {
    bounds = DecoratedBoundingBoxWithMarkers(object);
    for (const LayoutObject* child = object.SlowFirstChild(); child;
         child = child->NextSibling()) {
      if (child->IsSVGInline()) {
        bounds.Union(VisualOverflowRectInSvg(*child));
      }
    }
  }
  return svg_layout_support::ApplyFiltersToRect(object, bounds);
}

// SVGContentContainer::ComputeVisualOverflowRectIncludingFilters().
gfx::RectF VisualOverflowRectOfChildren(const LayoutObject& container) {
  gfx::RectF visual_overflow;
  for (const LayoutObject* child = container.SlowFirstChild(); child;
       child = child->NextSibling()) {
    if (SVGContentContainer::HasValidBoundingBoxForContainer(*child)) {
      visual_overflow.Union(child->LocalToSVGParentTransform().MapRect(
          VisualOverflowRectInSvg(*child)));
    }
  }
  return visual_overflow;
}

// The layer after `layer` among those in `stay_within`, null after the last.
const PaintLayer* NextInPreOrder(const PaintLayer& layer,
                                 const PaintLayer& stay_within) {
  if (const PaintLayer* const child = layer.FirstChild()) {
    return child;
  }
  for (const PaintLayer* current = &layer; current != &stay_within;
       current = current->Parent()) {
    if (const PaintLayer* const sibling = current->NextSibling()) {
      return sibling;
    }
  }
  return nullptr;
}

// PaintLayer::KnownToClipSubtreeToPaddingBox().
bool KnownToClipSubtreeToPaddingBox(const PaintLayer& layer) {
  const LayoutBox* const box = layer.GetLayoutBox();
  if (!box || layer.IsRootLayer() ||
      box->GetOverflowClipAxes() != kOverflowClipBothAxis ||
      box->Style().OverflowClipMargin()) {
    return false;
  }
  // HasNonContainedAbsolutePositionDescendant() and
  // HasFixedPositionDescendant().
  for (const PaintLayer* descendant = NextInPreOrder(layer, layer); descendant;
       descendant = NextInPreOrder(*descendant, layer)) {
    const LayoutObject& object = descendant->GetLayoutObject();
    if (object.IsFixedPositioned()
            ? !box->CanContainFixedPositionObjects()
            : object.IsAbsolutePositioned() &&
                  !object.Container()->IsDescendantOf(box)) {
      return false;
    }
  }
  return true;
}

}  // namespace

InkOverflow::InkOverflow() = default;

InkOverflow::~InkOverflow() = default;

PhysicalRect InkOverflow::InkOverflowRect(const PhysicalBoxFragment& fragment) {
  const LayoutObject* const object = fragment.GetLayoutObject();
  if (const auto* const replaced = DynamicTo<LayoutReplaced>(object)) {
    return VisualOverflowRect(*replaced);
  }
  const Rects rects = RectsOf(fragment);
  return ClipContents(
      rects.self, rects.contents, fragment.Style(),
      fragment.IsCSSBox() ? DynamicTo<LayoutBox>(object) : nullptr, &fragment);
}

PhysicalRect InkOverflow::InkOverflowRect(const InlineCursor& cursor) {
  const FragmentItem& item = *cursor.CurrentItem();
  if (const PhysicalBoxFragment* const fragment = item.BoxFragment()) {
    if (fragment->IsInlineBox() && !fragments_.contains(fragment)) {
      Rects rects{ComputeSelf(*fragment), ComputeDescendants(cursor)};
      rects.contents = Kept(rects.contents, item.Size());
      fragments_.insert_or_assign(fragment, rects);
    }
    return InkOverflowRect(*fragment);
  }
  if (const auto found = items_.find(&item); found != items_.end()) {
    return found->second;
  }

  PhysicalRect rect = item.LocalRect();
  if (item.IsText()) {
    rect = item.IsSvgText() ? ComputeSvgTextInkOverflow(item)
                            : ComputeHtmlTextInkOverflow(item);
  } else if (item.Type() == FragmentItem::kLine) {
    PhysicalRect contents = ComputeDescendants(cursor);
    if (const auto* const text_combine =
            DynamicTo<LayoutTextCombine>(item.GetLayoutObject())) [[unlikely]] {
      contents = text_combine->AdjustRectForBoundingBox(contents);
    }
    // Line boxes don't have self overflow. Compute content overflow only.
    rect.Unite(contents);
  }
  items_.insert_or_assign(&item, rect);
  return rect;
}

PhysicalRect InkOverflow::SelfInkOverflowRect(const InlineCursor& cursor) {
  const PhysicalBoxFragment* const fragment =
      cursor.CurrentItem()->BoxFragment();
  DCHECK(fragment);
  InkOverflowRect(cursor);
  return RectsOf(*fragment).self;
}

PhysicalRect InkOverflow::VisualOverflowRect(const LayoutBox& box) {
  if (const auto* const replaced = DynamicTo<LayoutReplaced>(box)) {
    const Rects rects = ComputeReplaced(*replaced);
    return ClipContents(rects.self, rects.contents, box.Style(), &box,
                        /*fragment=*/nullptr);
  }
  const PhysicalSize size = box.StitchedSize();
  const PhysicalRect border_box(PhysicalOffset(), size);
  const size_t count = box.PhysicalFragmentCount();
  if (count == 0) {
    return border_box;
  }
  if (count == 1) {
    return InkOverflowRect(*box.GetPhysicalFragment(0));
  }

  // LayoutBox::CopyVisualOverflowFromFragmentsWithoutInvalidations(): when
  // block-fragmented, stitch visual overflows from all fragments.
  const LayoutBox* const container = box.ContainingBlock();
  DCHECK(container);
  const bool is_horizontal = container->Style().IsHorizontalWritingMode();
  PhysicalRect self = border_box;
  PhysicalRect contents;
  LayoutUnit block_offset;
  for (size_t i = 0; i < count; ++i) {
    const PhysicalBoxFragment& fragment = *box.GetPhysicalFragment(i);
    // Stitch this fragment to the bottom of the last one in horizontal writing
    // mode, or to the right in vertical.
    const PhysicalOffset offset =
        is_horizontal ? PhysicalOffset(LayoutUnit(), block_offset)
                      : PhysicalOffset(block_offset, LayoutUnit());
    const Rects rects = RectsOf(fragment);
    self.Unite(rects.self + offset);
    if (!rects.contents.IsEmpty()) {
      contents.Unite(rects.contents + offset);
    }
    const BlockBreakToken* const break_token = fragment.GetBreakToken();
    // The overflow rectangle will represent the fragment(s) generated under the
    // first repeated root.
    if (!break_token || break_token->IsRepeated()) {
      break;
    }
    block_offset = break_token->ConsumedBlockSize();
  }
  return ClipContents(self, contents, box.Style(), &box, /*fragment=*/nullptr);
}

PhysicalRect InkOverflow::VisualOverflowRect(const LayoutInline& inline_box) {
  // LayoutInline::LinesVisualOverflowBoundingBox().
  PhysicalRect result;
  if (inline_box.IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveToIncludingCulledInline(inline_box);
    for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
      result.Unite(InkOverflowRect(cursor) +
                   cursor.Current().OffsetInContainerFragment());
    }
  }
  if (const LayoutUnit outline_outset =
          OutlineOutsetExtent(inline_box.Style())) {
    PhysicalRect outline = OutlineBounds(inline_box);
    if (!outline.IsEmpty()) {
      outline.Inflate(outline_outset);
      result.Unite(outline);
    }
  }
  return result;
}

InkOverflow::Rects InkOverflow::RectsOf(const PhysicalBoxFragment& fragment) {
  if (const auto found = fragments_.find(&fragment);
      found != fragments_.end()) {
    return found->second;
  }
  // An inline box is worked out by InkOverflowRect() of its item, which knows
  // what is in it.
  DCHECK(!fragment.IsInlineBox());
  Rects rects{ComputeSelf(fragment), ComputeContents(fragment)};
  rects.contents = Kept(rects.contents, fragment.Size());
  fragments_.insert_or_assign(&fragment, rects);
  return rects;
}

PhysicalRect InkOverflow::ComputeContents(const PhysicalBoxFragment& fragment) {
  PhysicalRect contents;
  const FragmentItems* const items = fragment.Items();
  if (items) {
    contents = ComputeItems(InlineCursor(fragment, *items));
  }
  // Even if this turned out to be an inline formatting context with fragment
  // items (handled above), we need to handle floating descendants. If a float
  // is block-fragmented, it is resumed as a regular box fragment child, rather
  // than becoming a fragment item.
  for (const PhysicalFragmentLink& child : fragment.Children()) {
    const auto* const child_box = DynamicTo<PhysicalBoxFragment>(child.get());
    if (!child_box || HasLayerThatPaintsItself(child_box) ||
        (items && !child_box->IsFloating())) {
      continue;
    }
    DCHECK(!child_box->IsOutOfFlowPositioned());
    contents.Unite(InkOverflowRect(*child_box) + child.Offset());
  }
  return contents;
}

PhysicalRect InkOverflow::ComputeSelf(const PhysicalBoxFragment& fragment) {
  const ComputedStyle& style = fragment.Style();
  PhysicalRect self = fragment.LocalRect();
  if (fragment.IsTableRow()) [[unlikely]] {
    // This is necessary because table-rows paints beyond border box if it
    // contains rowspanned cells.
    for (const PhysicalFragmentLink& child : fragment.Children()) {
      const auto& cell = To<PhysicalBoxFragment>(*child);
      if (cell.IsTableCell()) {
        self.Unite(InkOverflowRect(cell) + child.Offset());
      }
    }
  }
  self.Expand(BoxDecorationOutsets(style));
  if (style.HasOutline()) {
    PhysicalRect outline =
        fragment.IsCSSBox() ? OutlineBounds(fragment) : fragment.LocalRect();
    if (!outline.IsEmpty() || !fragment.IsInlineBox()) {
      outline.Inflate(OutlineOutsetExtent(style));
      self.Unite(outline);
    }
  }
  return self;
}

InkOverflow::Rects InkOverflow::ComputeReplaced(const LayoutReplaced& box) {
  const ComputedStyle& style = box.Style();
  const PhysicalRect border_box = PhysicalBorderBoxRect(box);
  Rects rects{border_box, PhysicalRect()};
  rects.self.Expand(BoxDecorationOutsets(style));
  if (style.HasOutline()) {
    PhysicalRect outline = border_box;
    outline.Inflate(OutlineOutsetExtent(style));
    rects.self.Unite(outline);
  }
  // LayoutSVGRoot::ComputeContentsVisualOverflow(). An image that object-fit
  // makes larger than its box has no such rect here.
  const auto* const svg_root = DynamicTo<LayoutSVGRoot>(box);
  if (svg_root && svg_root->GetOverflowClipAxes() == kNoOverflowClip) {
    const gfx::RectF contents = svg_root->LocalToBorderBoxTransform().MapRect(
        svg_layout_support::VisualRectInLocalSVGCoordinates(*svg_root));
    // Condition the visual overflow rect to avoid being clipped/culled out if
    // it is huge.
    rects.contents = Intersection(PhysicalRect::EnclosingRect(contents),
                                  PhysicalRect(InfiniteIntRect()));
  }
  return rects;
}

PhysicalRect InkOverflow::ComputeItems(InlineCursor cursor) {
  PhysicalRect contents;
  for (; cursor; cursor.MoveToNextSkippingChildren()) {
    const FragmentItem& item = *cursor.CurrentItem();
    if (item.IsLayoutObjectDestroyedOrMoved() ||
        HasLayerThatPaintsItself(item.BoxFragment())) [[unlikely]] {
      continue;
    }
    PhysicalRect rect = InkOverflowRect(cursor);
    if (item.IsText() && item.IsSvgText()) {
      rect.ExpandEdgesToPixelBoundaries();
    }
    if (!rect.IsEmpty()) {
      contents.Unite(rect + item.OffsetInContainerFragment());
    }
  }
  return contents;
}

PhysicalRect InkOverflow::ComputeDescendants(const InlineCursor& cursor) {
  // What the items give is relative to the inline formatting context. Make it
  // relative to the item.
  return ComputeItems(cursor.CursorForDescendants()) -
         cursor.Current().OffsetInContainerFragment();
}

PhysicalRect InkOverflow::VisualOverflowRect(
    const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return VisualOverflowRect(*box);
  }
  return VisualOverflowRect(To<LayoutInline>(object));
}

PhysicalRect InkOverflow::VisualOverflowRectIncludingFilters(
    const LayoutBoxModelObject& object) {
  const auto* const svg_root = DynamicTo<LayoutSVGRoot>(object);
  if (!svg_root) {
    return ApplyFiltersToRect(object, VisualOverflowRect(object));
  }
  const PhysicalRect contents =
      PhysicalRect::EnclosingRect(svg_root->LocalToBorderBoxTransform().MapRect(
          VisualOverflowRectOfChildren(*svg_root)));
  return Intersection(ApplyFiltersToRect(object, contents),
                      PhysicalRect(InfiniteIntRect()));
}

PhysicalRect InkOverflow::ApplyFiltersToRect(const LayoutBoxModelObject& object,
                                             const PhysicalRect& rect) {
  const ComputedStyle& style = object.Style();
  if (!HasReflection(object) && !style.HasFilter()) {
    return rect;
  }
  gfx::RectF float_rect(rect);
  if (const PaintLayer* const layer = LayerOf(object)) {
    const gfx::RectF filter_reference_box = FilterReferenceBox(*layer);
    if (!filter_reference_box.size().IsZero()) {
      float_rect.UnionEvenIfEmpty(filter_reference_box);
    }
    float_rect = MapRectForFilter(*layer, float_rect);
  } else {
    float_rect = svg_layout_support::ApplyFiltersToRect(object, float_rect);
  }
  return PhysicalRect::EnclosingRect(float_rect);
}

const PaintLayer* InkOverflow::LayerOf(const LayoutObject& object) {
  if (!HasLayer(object)) {
    return nullptr;
  }
  if (!layers_.contains(&object)) {
    const PaintLayerTree& tree = object.View()->HitTestLayers();
    // A <foreignObject> and what is in it have layers of a tree of their own.
    const LayoutObject* around = &object;
    while (around && !around->IsSVGForeignObject()) {
      around = around->Parent();
    }
    const PaintLayer& root =
        around ? tree.LayerOf(To<LayoutSVGForeignObject>(*around))
               : tree.RootLayer();
    for (const PaintLayer* layer = &root; layer;
         layer = NextInPreOrder(*layer, root)) {
      layers_.emplace(&layer->GetLayoutObject(), layer);
    }
  }
  const auto found = layers_.find(&object);
  CHECK(found != layers_.end());
  return found->second;
}

PhysicalRect InkOverflow::LocalBoundingBox(const PaintLayer& layer) {
  PhysicalRect rect = VisualOverflowRect(layer.GetLayoutObject());
  if (layer.IsRootLayer()) {
    rect.Unite(PhysicalRect(
        rect.offset,
        PhysicalBorderBoxRect(*layer.GetLayoutObject().View()).size));
  }
  return rect;
}

PhysicalRect InkOverflow::LocalBoundingBoxIncludingSelfPaintingDescendants(
    const PaintLayer& layer) {
  PhysicalRect result = LocalBoundingBox(layer);
  // The overflow already includes the bounds of the descendants that don't
  // paint themselves. If the layer is known to clip the whole subtree, then
  // there is no need to expand for children. The clip of the layer is always
  // applied.
  if (!layer.HasSelfPaintingLayerDescendant() ||
      KnownToClipSubtreeToPaddingBox(layer)) {
    return result;
  }

  const LayoutBoxModelObject& object = layer.GetLayoutObject();
  const auto expand = [&](const PaintLayer& child) {
    if (!child.IsSelfPaintingLayer()) {
      return;
    }
    PhysicalRect added_rect =
        MapRect(child, LocalBoundingBoxIncludingSelfPaintingDescendants(child));
    added_rect.Move(
        LocalToAncestorPoint(child.GetLayoutObject(), PhysicalOffset(), &object,
                             {MapCoordinatesMode::kIgnoreTransforms}));
    result.Unite(added_rect);
  };
  // The children that PaintLayerPaintOrderIterator gives, in any order.
  for (const PaintLayer* child = layer.FirstChild(); child;
       child = child->NextSibling()) {
    if (!IsStacked(child->GetLayoutObject())) {
      expand(*child);
    }
  }
  if (IsStackingContext(object)) {
    for (const auto* const list :
         {&layer.NegZOrderList(), &layer.PosZOrderList()}) {
      for (size_t i = 0; i < list->size(); ++i) {
        expand(*(*list)[i]);
      }
    }
  }
  return result;
}

PhysicalRect InkOverflow::MapRect(const PaintLayer& layer,
                                  const PhysicalRect& rect) {
  PhysicalRect result = rect;
  if (layer.GetLayoutObject().Style().HasFilter() ||
      HasReflection(layer.GetLayoutObject())) {
    result = PhysicalRect::EnclosingRect(
        MapRectForFilter(layer, gfx::RectF(result)));
  }
  if (const gfx::Transform* const transform = layer.Transform()) {
    result =
        PhysicalRect::EnclosingRect(transform->MapRect(gfx::RectF(result)));
  }
  return result;
}

gfx::RectF InkOverflow::FilterReferenceBox(const PaintLayer& layer) {
  const LayoutBoxModelObject& object = layer.GetLayoutObject();
  if (!HasReflection(object) &&
      !HasFilterEffectThatMovesPixels(object, object.Style().Filter())) {
    return gfx::RectF();
  }
  const auto found = reference_boxes_.find(&layer);
  if (found != reference_boxes_.end()) {
    return found->second;
  }
  const gfx::RectF reference_box(
      LocalBoundingBoxIncludingSelfPaintingDescendants(layer));
  reference_boxes_.emplace(&layer, reference_box);
  return reference_box;
}

FilterGeometry InkOverflow::FilterGeometryOf(const PaintLayer& layer) {
  const LayoutBoxModelObject& object = layer.GetLayoutObject();
  const float zoom = object.Style().EffectiveZoom();
  // ComputeFilterViewport().
  const auto* const inline_box = DynamicTo<LayoutInline>(object);
  const gfx::SizeF viewport(inline_box
                                ? inline_box->PhysicalLinesBoundingBox().size
                                : layer.GetLayoutBox()->StitchedSize());
  return {.reference_box = gfx::ScaleRect(FilterReferenceBox(layer), 1 / zoom),
          .viewport = gfx::ScaleSize(viewport, 1 / zoom),
          .zoom = zoom};
}

gfx::RectF InkOverflow::MapRectInEffect(const LayoutObject& object,
                                        const gfx::RectF& rect) {
  // UpdateFilterEffect().
  const ComputedStyle& style = object.Style();
  const PaintLayer* const layer = LayerOf(object);
  const bool has_reflection = HasReflection(object);
  // Such a filter gives all that it draws, whatever `rect` is.
  const bool is_for_all =
      has_reflection || HasReferenceFilterEffect(object, style.Filter());
  gfx::RectF result = rect;
  FilterGeometry geometry;
  if (!layer) {
    geometry = svg_layout_support::FilterGeometryOf(object);
    geometry.shorthand_scale = 1 / style.EffectiveZoom();
    if (is_for_all) {
      result = svg_layout_support::VisualRectInLocalSVGCoordinates(object);
    }
  } else if (is_for_all) {
    geometry = FilterGeometryOf(*layer);
    result = FilterReferenceBox(*layer);
  }
  result = MapRectForFilters(object, style.Filter(), geometry,
                             FilterBounds::kComposited,
                             gfx::RectF(gfx::ToEnclosingRect(result)));
  if (has_reflection) {
    result = gfx::RectF(
        gfx::ToEnclosingRect(Reflect(To<LayoutBox>(object), result)));
  }
  return result;
}

gfx::RectF InkOverflow::MapRectForFilter(const PaintLayer& layer,
                                         const gfx::RectF& rect) {
  const LayoutBoxModelObject& object = layer.GetLayoutObject();
  const ComputedStyle& style = object.Style();
  gfx::RectF result = rect;
  if (HasFilterEffectThatMovesPixels(object, style.Filter())) {
    result =
        MapRectForFilters(object, style.Filter(), FilterGeometryOf(layer),
                          FilterBounds::kPainted, result);
  }
  if (HasReflection(object)) {
    result = Reflect(To<LayoutBox>(object), result);
  }
  return result;
}

}  // namespace mitto
