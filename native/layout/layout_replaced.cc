// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2009 Apple Inc. All rights reserved.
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

#include "mitto/layout/layout_replaced.h"

#include <optional>

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/basic_shape_path.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_box_types.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

LayoutReplaced::LayoutReplaced(Node* node) : LayoutBox(node) {
  AddType(kReplaced);
}

const char* LayoutReplaced::GetName() const {
  return "LayoutReplaced";
}

bool LayoutReplaced::RespectsCSSOverflow() const {
  const Element* const element = GetElement();
  return element && element->IsReplacedElementRespectingCSSOverflow();
}

PhysicalNaturalSizingInfo LayoutReplaced::GetNaturalDimensions() const {
  return PhysicalNaturalSizingInfo::MakeFixed(PhysicalSize());
}

PhysicalNaturalSizingInfo LayoutReplaced::ComputeNaturalSizingInfo() const {
  DCHECK(!ShouldApplySizeContainment());
  PhysicalNaturalSizingInfo sizing_info = GetNaturalDimensions();

  if (const std::optional<PhysicalRect> view_box =
          ComputeObjectViewBoxRect(sizing_info)) {
    sizing_info.size = view_box->size;
    if (!sizing_info.aspect_ratio.IsEmpty()) {
      sizing_info.aspect_ratio = sizing_info.size;
    }
  }
  return sizing_info;
}

bool LayoutReplaced::ShouldApplyObjectViewBox() const {
  return true;
}

std::optional<PhysicalRect> LayoutReplaced::ComputeObjectViewBoxRect(
    const PhysicalNaturalSizingInfo& sizing_info) const {
  const CssValue* const object_view_box = Style().ObjectViewBox();
  if (!object_view_box) [[likely]] {
    return std::nullopt;
  }
  if (!sizing_info.has_width || !sizing_info.has_height) {
    return std::nullopt;
  }
  if (!ShouldApplyObjectViewBox()) {
    return std::nullopt;
  }
  if (sizing_info.size.IsEmpty()) {
    return std::nullopt;
  }

  // Blink's shape has its lengths with the zoom in them.
  const std::optional<Path> path = GetBasicShapePath(
      *object_view_box, gfx::RectF(gfx::SizeF(sizing_info.size)),
      Style().EffectiveZoom());
  // It is inset(), or what computes to that.
  CHECK(path);

  const PhysicalRect view_box_rect =
      PhysicalRect::EnclosingRect(path->BoundingRect());
  if (view_box_rect.IsEmpty() ||
      view_box_rect == PhysicalRect(PhysicalOffset(), sizing_info.size)) {
    return std::nullopt;
  }
  return view_box_rect;
}

PhysicalRect LayoutReplaced::ComputeObjectFitAndPositionRect(
    const PhysicalRect& base_content_rect,
    const PhysicalNaturalSizingInfo& sizing_info) const {
  const PhysicalSize natural_size = sizing_info.size;
  const PhysicalSize aspect_ratio = sizing_info.aspect_ratio;
  if (natural_size.IsEmpty() && aspect_ratio.IsEmpty()) {
    return base_content_rect;
  }

  const EObjectFit object_fit = Style().GetObjectFit();
  PhysicalSize scaled_natural_size = natural_size;
  PhysicalSize object_size = base_content_rect.size;
  switch (object_fit) {
    case EObjectFit::kScaleDown:
      // Srcset images have an intrinsic size depending on their destination,
      // but with object-fit: scale-down they need to use the underlying image
      // src's size. So revert back to the original size in that case.
      if (const auto* const image = DynamicTo<LayoutImage>(this)) {
        scaled_natural_size.Scale(1.0f / image->ImageDevicePixelRatio());
      }
      [[fallthrough]];
    case EObjectFit::kContain:
    case EObjectFit::kCover:
      if (!aspect_ratio.IsEmpty()) {
        object_size = object_size.FitToAspectRatio(
            aspect_ratio, object_fit == EObjectFit::kCover
                              ? kAspectRatioFitGrow
                              : kAspectRatioFitShrink);
      }
      if (object_fit != EObjectFit::kScaleDown ||
          object_size.width <= scaled_natural_size.width) {
        break;
      }
      [[fallthrough]];
    case EObjectFit::kNone:
      object_size =
          natural_size.IsEmpty()
              ? ConcreteObjectSize(sizing_info, base_content_rect.size)
              : scaled_natural_size;
      break;
    case EObjectFit::kFill:
      break;
  }

  const LengthPoint& position = Style().ObjectPosition();
  const PhysicalOffset object_offset(
      MinimumValueForLength(position.X(),
                            base_content_rect.Width() - object_size.width),
      MinimumValueForLength(position.Y(),
                            base_content_rect.Height() - object_size.height));
  return {base_content_rect.offset + object_offset, object_size};
}

PhysicalRect LayoutReplaced::ReplacedContentRect() const {
  // ComputeReplacedContentRect().
  const PhysicalRect base_content_rect = PhysicalContentBoxRect(*this);
  const PhysicalNaturalSizingInfo sizing_info = GetNaturalDimensions();
  const std::optional<PhysicalRect> view_box =
      ComputeObjectViewBoxRect(sizing_info);
  if (!view_box) {
    return ComputeObjectFitAndPositionRect(base_content_rect, sizing_info);
  }

  // Compute the paint rect based on bounds provided by the view box.
  const PhysicalRect view_box_paint_rect = ComputeObjectFitAndPositionRect(
      base_content_rect, PhysicalNaturalSizingInfo::MakeFixed(view_box->size));
  if (view_box_paint_rect.IsEmpty()) {
    return view_box_paint_rect;
  }
  // Scale the original image bounds, and the offset from their origin, by the
  // scale applied to the view box.
  const LayoutUnit width = view_box_paint_rect.Width();
  const LayoutUnit height = view_box_paint_rect.Height();
  return PhysicalRect(
      view_box_paint_rect.offset -
          PhysicalOffset(view_box->X().MulDiv(width, view_box->Width()),
                         view_box->Y().MulDiv(height, view_box->Height())),
      PhysicalSize(sizing_info.size.width.MulDiv(width, view_box->Width()),
                   sizing_info.size.height.MulDiv(height, view_box->Height())));
}

bool LayoutReplaced::ClipsToContentBox() const {
  if (!RespectsCSSOverflow()) {
    // If an svg is clipped, it is guaranteed to be clipped to the element's
    // content box.
    return !IsSVGRoot() || GetOverflowClipAxes() == kOverflowClipBothAxis;
  }
  const std::optional<StyleOverflowClipMargin>& margin =
      Style().OverflowClipMargin();
  return GetOverflowClipAxes() == kOverflowClipBothAxis && margin &&
         margin->GetReferenceBox() ==
             StyleOverflowClipMargin::ReferenceBox::kContentBox &&
         !margin->GetMargin();
}

}  // namespace mitto
