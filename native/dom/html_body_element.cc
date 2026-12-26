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

#include <stdint.h>

#include <optional>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_body_element.h"
#include "mitto/css/color.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handler_attributes.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/presentational_hints.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/window.h"
#include "mitto/style/system_colors.h"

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

void HTMLBodyElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  LinkColorChanged(name, new_value);
  HTMLElement::AttributeChanged(name, old_value, new_value);
}

Node::InsertionNotificationRequest HTMLBodyElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  if (GetDocument().FirstBodyElement() == this) {
    const Element* next = NextElementSibling();
    while (next && !next->HasHTMLTagName(u"body")) {
      next = next->NextElementSibling();
    }
    if (next) {
      style_invalidation::DidChangeFirstBodyElement(GetDocument());
    }
  }
  return InsertionNotificationRequest::
      kInsertionShouldCallDidNotifySubtreeInsertions;
}

void HTMLBodyElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  if (&insertion_point == GetDocument().DocumentElement()) {
    style_invalidation::DidChangeFirstBodyElement(GetDocument());
  }
}

void HTMLBodyElement::DidNotifySubtreeInsertionsToDocument() {
  const Window* const window = GetDocument().DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  const HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  if (!owner) {
    return;
  }
  const int32_t margin_width = owner->MarginWidth();
  const int32_t margin_height = owner->MarginHeight();
  if (margin_width != -1) {
    SetReflectedIntegerAttribute(u"marginwidth", margin_width);
  }
  if (margin_height != -1) {
    SetReflectedIntegerAttribute(u"marginheight", margin_height);
  }
}

void HTMLBodyElement::DidCloneAttributes() {
  for (const Attribute& attribute : attributes()) {
    LinkColorChanged(attribute.name, &attribute.value);
  }
  HTMLElement::DidCloneAttributes();
}

void HTMLBodyElement::LinkColorChanged(const QualifiedName& name,
                                       const std::u16string* value) {
  // No link counts as visited, whose color vlink is.
  const bool is_active = name.local_name == u"alink";
  if (name.namespace_uri || (!is_active && name.local_name != u"link")) {
    return;
  }
  const std::optional<Color> color =
      value ? ParseColorWithLegacyRules(*value) : std::nullopt;
  if (value && !color) {
    return;
  }
  TextLinkColors& colors = GetDocument().GetTextLinkColors();
  (is_active ? colors.active_link : colors.link) = color;
  IncrementStyleVersion();
}

std::u16string_view HTMLBodyElement::WindowEventNameForAttributeName(
    const QualifiedName& name) const {
  return BodyWindowEventNameForAttributeName(name);
}

}  // namespace mitto
