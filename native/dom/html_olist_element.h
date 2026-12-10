// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2010 Apple Inc. All rights reserved.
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
// The ol element.
//
// Upstream: third_party/blink/renderer/core/html/html_olist_element.h
// Upstream: third_party/blink/renderer/core/html/html_olist_element.cc

#ifndef MITTO_DOM_HTML_OLIST_ELEMENT_H_
#define MITTO_DOM_HTML_OLIST_ELEMENT_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLOListElement final : public HTMLElement {
 public:
  static HTMLOListElement* Create(Document& document);

  explicit HTMLOListElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface beyond its reflected attributes: the start
  // attribute's integer, else 1, which reversed leaves alone, as Blink's
  // start() gives it without layout.
  int32_t Start() const;
  void SetStart(int32_t start);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_OLIST_ELEMENT_H_
