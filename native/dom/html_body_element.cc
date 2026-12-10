// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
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

#include "mitto/dom/html_body_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_body_element.h"
#include "mitto/dom/event_handler_attributes.h"

namespace mitto {

// static
HTMLBodyElement* HTMLBodyElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLBodyElement>(document);
}

HTMLBodyElement::HTMLBodyElement(Document& document)
    : HTMLElement(document, u"body") {}

const bindings::WrapperTypeInfo* HTMLBodyElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLBodyElement::kWrapperTypeInfo;
}

std::u16string_view HTMLBodyElement::WindowEventNameForAttributeName(
    const QualifiedName& name) const {
  return BodyWindowEventNameForAttributeName(name);
}

}  // namespace mitto
