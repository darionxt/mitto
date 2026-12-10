// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2008, 2009, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2009, 2011 Apple Inc. All rights reserved.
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

#ifndef MITTO_DOM_HTML_AREA_ELEMENT_H_
#define MITTO_DOM_HTML_AREA_ELEMENT_H_

#include <string>

#include "mitto/dom/html_anchor_element.h"

namespace mitto {

class HTMLAreaElement final : public HTMLAnchorElementBase {
 public:
  static HTMLAreaElement* Create(Document& document);

  explicit HTMLAreaElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_AREA_ELEMENT_H_
