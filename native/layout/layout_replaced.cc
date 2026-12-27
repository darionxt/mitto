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
#include "mitto/geometry/path.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/style/basic_shape_path.h"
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

}  // namespace mitto
