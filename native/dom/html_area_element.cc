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

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_area_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_collection.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"

namespace mitto {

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
