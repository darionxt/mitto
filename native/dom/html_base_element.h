// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2008, 2009, 2010 Apple Inc. All rights reserved.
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
// The base element, whose href gives its document's base URL.
//
// Upstream: third_party/blink/renderer/core/html/html_base_element.h
// Upstream: third_party/blink/renderer/core/html/html_base_element.cc

#ifndef MITTO_DOM_HTML_BASE_ELEMENT_H_
#define MITTO_DOM_HTML_BASE_ELEMENT_H_

#include <string>

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLBaseElement final : public HTMLElement {
 public:
  static HTMLBaseElement* Create(Document& document);

  explicit HTMLBaseElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. href is resolved against the document's
  // fallback base URL, which a base element cannot change.
  std::u16string Href() const;
  void SetHref(const std::u16string& href);

  // Node's.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  // Element's.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_BASE_ELEMENT_H_
