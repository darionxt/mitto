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
// Upstream: third_party/blink/renderer/core/svg/svg_text_path_element.cc

#include "mitto/dom/svg_text_path_element.h"

#include <string>
#include <string_view>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_text_path_element.h"
#include "mitto/css/svg_path.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_uri_reference.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/basic_shape_path.h"

namespace mitto {

namespace {

constexpr std::u16string_view kMethodKeywords[] = {u"align", u"stretch"};
constexpr SVGEnumerationMap kMethods{kMethodKeywords, 2};
constexpr std::u16string_view kSpacingKeywords[] = {u"auto", u"exact"};
constexpr SVGEnumerationMap kSpacings{kSpacingKeywords, 2};
constexpr std::u16string_view kSideKeywords[] = {u"left", u"right"};
constexpr SVGEnumerationMap kSides{kSideKeywords, 2};

}  // namespace

// static
SVGTextPathElement* SVGTextPathElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<SVGTextPathElement>(document);
}

SVGTextPathElement::SVGTextPathElement(Document& document)
    : SVGTextContentElement(document, u"textPath") {}

const bindings::WrapperTypeInfo* SVGTextPathElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8SVGTextPathElement::kWrapperTypeInfo;
}

void SVGTextPathElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(target_id_observer_);
  SVGTextContentElement::Trace(visitor);
}

SVGAnimatedLength* SVGTextPathElement::StartOffset() {
  return AnimatedLength(u"startOffset", SVGLengthMode::kWidth,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedEnumeration* SVGTextPathElement::Method() {
  return AnimatedEnumeration(u"method", kMethods, 1);
}

SVGAnimatedEnumeration* SVGTextPathElement::Spacing() {
  return AnimatedEnumeration(u"spacing", kSpacings, 2);
}

SVGAnimatedEnumeration* SVGTextPathElement::Side() {
  return AnimatedEnumeration(u"side", kSides, 1);
}

Path SVGTextPathElement::PathOfAttribute() const {
  const std::u16string* const path = FindAttribute(u"path");
  return path ? GetUnzoomedPath(ParseSvgPathUntilError(*path)) : Path();
}

Node::InsertionNotificationRequest SVGTextPathElement::InsertedInto(
    Node& insertion_point) {
  SVGTextContentElement::InsertedInto(insertion_point);
  BuildPendingResource();
  return InsertionNotificationRequest::kInsertionDone;
}

void SVGTextPathElement::RemovedFrom(Node& insertion_point) {
  SVGTextContentElement::RemovedFrom(insertion_point);
  if (insertion_point.IsConnected()) {
    ClearResourceReferences();
  }
}

void SVGTextPathElement::ReferenceTargetChanged() {
  BuildPendingResource();
}

void SVGTextPathElement::SvgAttributeChanged(const QualifiedName& name) {
  if (IsSVGURIReferenceAttribute(name)) {
    BuildPendingResource();
    return;
  }
  // `side`, which Blink has here too, is behind a flag that is off in Chrome.
  if (!name.namespace_uri &&
      (name.local_name == u"startOffset" || name.local_name == u"method" ||
       name.local_name == u"spacing" || name.local_name == u"path")) {
    if (LayoutObject* const layout_object = GetLayoutObject()) {
      layout_object->SetNeedsLayout();
    }
    return;
  }
  SVGTextContentElement::SvgAttributeChanged(name);
}

void SVGTextPathElement::BuildPendingResource() {
  ClearResourceReferences();
  if (!IsConnected()) {
    return;
  }
  Node& scope = OriginatingTreeScopeOf(*this);
  const std::u16string id =
      SVGFragmentIdentifier(SVGHrefString(*this), scope.GetDocument());
  if (!id.empty()) {
    target_id_observer_ = ObserveSVGReferenceTarget(*this, scope, id);
    if (Element* const target = ElementByIdIn(scope, id);
        IsSVGElementNamed(target, u"path")) {
      // Any change of the target that leads to a layout of it informs this one,
      // so that it can react to it.
      AddReferenceTo(static_cast<SVGElement&>(*target));
    }
  }

  if (LayoutObject* const layout_object = GetLayoutObject()) {
    layout_object->SetNeedsLayout();
  }
}

void SVGTextPathElement::ClearResourceReferences() {
  if (target_id_observer_) {
    target_id_observer_->Unregister();
    target_id_observer_ = nullptr;
  }
  RemoveAllOutgoingReferences();
}

}  // namespace mitto
