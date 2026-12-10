// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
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
// The title element, whose text is the document's title.
//
// Upstream: third_party/blink/renderer/core/html/html_title_element.h
// Upstream: third_party/blink/renderer/core/html/html_title_element.cc

#ifndef MITTO_DOM_HTML_TITLE_ELEMENT_H_
#define MITTO_DOM_HTML_TITLE_ELEMENT_H_

#include <string>

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLTitleElement final : public HTMLElement {
 public:
  static HTMLTitleElement* Create(Document& document);

  explicit HTMLTitleElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string Text() const { return ChildTextContent(); }
  void SetText(const std::u16string& text);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_TITLE_ELEMENT_H_
