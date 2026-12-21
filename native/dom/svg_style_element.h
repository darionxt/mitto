// Copyright (C) 2004, 2005 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2006 Apple Inc. All rights reserved.
// Copyright (C) 2009 Cameron McCormack <cam@mcc.id.au>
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
// SVG's style element, whose sheet is StyleElement's. It fires error at the
// element for text that the policies refuse or an import that fails, and never
// load, as Blink's has it.
//
// Upstream: third_party/blink/renderer/core/svg/svg_style_element.h
// Upstream: third_party/blink/renderer/core/svg/svg_style_element.cc

#ifndef MITTO_DOM_SVG_STYLE_ELEMENT_H_
#define MITTO_DOM_SVG_STYLE_ELEMENT_H_

#include <string>

#include "mitto/dom/style_element.h"
#include "mitto/dom/svg_element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class SVGStyleElement final : public SVGElement, public StyleElement {
 public:
  static SVGStyleElement* Create(Document& document);

  explicit SVGStyleElement(Document& document);
  ~SVGStyleElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface that StyleElement has not, each the attribute
  // of its name or "".
  std::u16string Type() const;
  void SetType(const std::u16string& type);
  std::u16string Media() const;
  void SetMedia(const std::u16string& media);
  std::u16string Title() const;
  void SetTitle(const std::u16string& title);

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 private:
  // StyleElement:
  Element& StyleNode() override;
  void NotifyLoadedSheet(bool error) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_STYLE_ELEMENT_H_
