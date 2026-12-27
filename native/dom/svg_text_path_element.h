// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2010 Rob Buis <rwlbuis@gmail.com>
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
// The <textPath>, whose text is on the path of its `path` attribute, or else on
// that of the <path> element that its href names.
//
// Upstream: third_party/blink/renderer/core/svg/svg_text_path_element.h
// Upstream: third_party/blink/renderer/core/svg/svg_text_path_element.cc

#ifndef MITTO_DOM_SVG_TEXT_PATH_ELEMENT_H_
#define MITTO_DOM_SVG_TEXT_PATH_ELEMENT_H_

#include "mitto/dom/svg_elements.h"
#include "mitto/geometry/path.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class IdTargetObserver;

class SVGTextPathElement final : public SVGTextContentElement {
 public:
  static SVGTextPathElement* Create(Document& document);

  explicit SVGTextPathElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  SVGAnimatedLength* StartOffset();
  SVGAnimatedEnumeration* Method();
  SVGAnimatedEnumeration* Spacing();
  SVGAnimatedEnumeration* Side();

  // The path of its `path` attribute, or an empty one.
  Path PathOfAttribute() const;

  // Node's:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;

  // SVGElement's:
  void ReferenceTargetChanged() override;

 protected:
  void SvgAttributeChanged(const QualifiedName& name) override;

 private:
  void BuildPendingResource();
  void ClearResourceReferences();

  cppgc::Member<IdTargetObserver> target_id_observer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_TEXT_PATH_ELEMENT_H_
