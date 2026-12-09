// Copyright (C) 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/dom/script_element_base.h"

#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/svg_elements.h"

namespace mitto {

ScriptElementBase* ToScriptElement(Element& element) {
  // The element factories make each script element of the two namespaces
  // one of these.
  if (element.HasHTMLTagName(u"script")) {
    return static_cast<HTMLScriptElement*>(&element);
  }
  if (element.LocalName() == u"script" &&
      element.NamespaceURI() == html_names::kSvgNamespace) {
    return static_cast<SVGScriptElement*>(&element);
  }
  return nullptr;
}

}  // namespace mitto
