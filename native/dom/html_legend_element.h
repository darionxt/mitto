// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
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
// The legend element, as Blink's HTMLLegendElement: its form is its parent
// fieldset's, or null under anything else.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_legend_element.cc

#ifndef MITTO_DOM_HTML_LEGEND_ELEMENT_H_
#define MITTO_DOM_HTML_LEGEND_ELEMENT_H_

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLLegendElement final : public HTMLElement {
 public:
  static HTMLLegendElement* Create(Document& document);

  explicit HTMLLegendElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface beyond its reflected attributes.
  HTMLElement* FormForBinding() const;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_LEGEND_ELEMENT_H_
