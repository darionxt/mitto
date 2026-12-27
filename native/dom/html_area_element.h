// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2008, 2009, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2009, 2011 Apple Inc. All rights reserved.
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
//
// The area element, a hyperlink, with the URL's parts of its href.
//
// Upstream: third_party/blink/renderer/core/html/html_area_element.h
// Upstream: third_party/blink/renderer/core/html/html_area_element.cc
// Upstream: third_party/blink/renderer/core/html/html_map_element.cc

#ifndef MITTO_DOM_HTML_AREA_ELEMENT_H_
#define MITTO_DOM_HTML_AREA_ELEMENT_H_

#include <string>

#include "mitto/dom/html_anchor_element.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/physical_offset.h"

namespace mitto {

class LayoutBox;

class HTMLAreaElement final : public HTMLAnchorElementBase {
 public:
  static HTMLAreaElement* Create(Document& document);

  explicit HTMLAreaElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Element's: an area goes by the style of the image whose map holds it, as
  // it has no box of its own, and skips the anchor's rules for a click and
  // for sequential navigation.
  bool IsFocusableStyle() const override;
  FocusableState IsFocusableState() const override;
  bool IsKeyboardFocusable() const override;
  // The image scrolls into view for it, too.
  void UpdateSelectionOnFocus(SelectionBehaviorOnFocus behavior,
                              const bindings::FocusOptions& options) override;

  // Whether its shape is the whole image.
  bool IsDefault() const;
  // Whether the point, from the corner of the image's border box, is in its
  // shape.
  bool PointInArea(const PhysicalOffset& location,
                   const LayoutBox& image_box) const;

 private:
  enum class Shape { kDefault, kPoly, kRect, kCircle };
  Shape GetShape() const;
  // The shape that coords gives, before zoom. Blink keeps it.
  Path CoordsPath() const;
  // The first image of the document whose usemap names the map that holds
  // the area, by its name or its ID, as HTMLMapElement::ImageElement() finds
  // it, or null.
  Element* ImageElement() const;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_AREA_ELEMENT_H_
