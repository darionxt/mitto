// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
// The body element.
//
// Upstream: third_party/blink/renderer/core/html/html_body_element.h
// Upstream: third_party/blink/renderer/core/html/html_body_element.cc

#ifndef MITTO_DOM_HTML_BODY_ELEMENT_H_
#define MITTO_DOM_HTML_BODY_ELEMENT_H_

#include <string>
#include <string_view>

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLBodyElement final : public HTMLElement {
 public:
  static HTMLBodyElement* Create(Document& document);

  explicit HTMLBodyElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Element's: the colors of the document's links are those that the last
  // attribute names, of any body element in or out of the document.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  // Node's: a body element that goes into a frame's document takes the margins
  // that the element of the frame asks for, as attributes of its own. Where
  // another one becomes the document's first, its styles hear of it.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;

 protected:
  void DidCloneAttributes() override;
  // HTMLElement's: the window's handlers of Blink's
  // HTMLBodyElement::ParseAttribute().
  std::u16string_view WindowEventNameForAttributeName(
      const QualifiedName& name) const override;

 private:
  void LinkColorChanged(const QualifiedName& name, const std::u16string* value);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_BODY_ELEMENT_H_
