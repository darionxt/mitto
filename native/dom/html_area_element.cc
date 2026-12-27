// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2009, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2008, 2009, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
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

#include "mitto/dom/html_area_element.h"

#include <vector>

#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_area_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// Adapt a double to the allowed range of a LayoutUnit and narrow it to float
// precision.
float ClampCoordinate(double value) {
  return LayoutUnit(value).ToFloat();
}

}  // namespace

// static
HTMLAreaElement* HTMLAreaElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLAreaElement>(document);
}

HTMLAreaElement::HTMLAreaElement(Document& document)
    : HTMLAnchorElementBase(document, u"area") {}

const bindings::WrapperTypeInfo* HTMLAreaElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLAreaElement::kWrapperTypeInfo;
}

bool HTMLAreaElement::IsFocusableStyle() const {
  Element* const image = ImageElement();
  if (!image) {
    return false;
  }
  GetDocument().UpdateStyleAndLayoutTree();
  const LayoutObject* const layout_object = image->GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  const ComputedStyle& style = layout_object->Style();
  return !style.IsInert() && style.Visibility() == EVisibility::kVisible &&
         TabIndex() >= 0 && SupportsFocus() != FocusableState::kNotFocusable;
}

Element::FocusableState HTMLAreaElement::IsFocusableState() const {
  return HTMLElement::IsFocusableState();
}

bool HTMLAreaElement::IsKeyboardFocusable() const {
  return Element::IsKeyboardFocusable();
}

HTMLAreaElement::Shape HTMLAreaElement::GetShape() const {
  const std::u16string* const value = FindAttribute(u"shape");
  const auto is = [value](std::u16string_view name) {
    return value && base::EqualsCaseInsensitiveASCII(*value, name);
  };
  if (is(u"default")) {
    return Shape::kDefault;
  }
  if (is(u"circle") || is(u"circ")) {
    return Shape::kCircle;
  }
  if (is(u"polygon") || is(u"poly")) {
    return Shape::kPoly;
  }
  // The missing (and implicitly invalid) value default for the 'shape'
  // attribute is 'rect'.
  return Shape::kRect;
}

bool HTMLAreaElement::IsDefault() const {
  return GetShape() == Shape::kDefault;
}

bool HTMLAreaElement::PointInArea(const PhysicalOffset& location,
                                  const LayoutBox& image_box) const {
  const gfx::PointF point(location);
  if (IsDefault()) {
    // No need to zoom because it is already applied in the box's size.
    return Path::MakeRect(gfx::RectF(PhysicalRect(PhysicalOffset(),
                                                  image_box.StitchedSize())))
        .Contains(point);
  }
  const Path path = CoordsPath();
  // Zoom the path into coordinates of the image's box.
  const float zoom_factor = image_box.Style().EffectiveZoom();
  if (zoom_factor == 1.0f) {
    return path.Contains(point);
  }
  return PathBuilder(path)
      .Transform(AffineTransform::MakeScale(zoom_factor))
      .Finalize()
      .Contains(point);
}

Path HTMLAreaElement::CoordsPath() const {
  const std::u16string* const value = FindAttribute(u"coords");
  if (!value) {
    return Path();
  }
  const std::vector<double> coords =
      ParseHTMLListOfFloatingPointNumbers(*value);
  const auto point = [&coords](size_t index) {
    return gfx::PointF(ClampCoordinate(coords[index]),
                       ClampCoordinate(coords[index + 1]));
  };
  switch (GetShape()) {
    case Shape::kPoly: {
      if (coords.size() < 6) {
        return Path();
      }
      PathBuilder builder;
      builder.MoveTo(point(0));
      for (size_t i = 1; i < coords.size() / 2; ++i) {
        builder.LineTo(point(i * 2));
      }
      builder.Close();
      builder.SetFillType(SkPathFillType::kEvenOdd);
      return builder.Finalize();
    }
    case Shape::kCircle: {
      if (coords.size() < 3 || !(coords[2] > 0)) {
        return Path();
      }
      const float r = ClampCoordinate(coords[2]);
      return Path::MakeEllipse(point(0), r, r);
    }
    case Shape::kRect:
      if (coords.size() < 4) {
        return Path();
      }
      return Path::MakeRect(gfx::BoundingRect(point(0), point(2)));
    case Shape::kDefault:
      NOTREACHED();
  }
}

void HTMLAreaElement::UpdateSelectionOnFocus(
    SelectionBehaviorOnFocus behavior,
    const bindings::FocusOptions& options) {
  GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
  if (!IsFocusable()) {
    return;
  }
  if (Element* const image = ImageElement()) {
    image->UpdateSelectionOnFocus(behavior, options);
  }
}

Element* HTMLAreaElement::ImageElement() const {
  const Element* map = nullptr;
  for (const Element* ancestor = ParentElement(); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasHTMLTagName(u"map")) {
      map = ancestor;
      break;
    }
  }
  if (!map) {
    return nullptr;
  }
  const std::u16string* const name = map->FindAttribute(u"name");
  const std::u16string* const id = map->FindAttribute(u"id");
  HTMLCollection* const images = GetDocument().Images();
  for (uint32_t i = 0; Element* const image = images->Item(i); ++i) {
    // usemap starts with the '#' that it drops.
    const std::u16string* const use_map = image->FindAttribute(u"usemap");
    if (!use_map || use_map->size() <= 1) {
      continue;
    }
    const std::u16string_view use_map_name =
        std::u16string_view(*use_map).substr(1);
    if ((name && use_map_name == *name) || (id && use_map_name == *id)) {
      return image;
    }
  }
  return nullptr;
}

}  // namespace mitto
