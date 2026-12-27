// Copyright (C) 2004, 2005 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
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

#include "mitto/layout/svg/layout_svg_transformable_container.h"

#include "mitto/dom/node.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

bool HasValidPredecessor(const Node& node) {
  for (Node* previous = node.PreviousSibling(); previous;
       previous = previous->PreviousSibling()) {
    if (IsSVGElement(previous) &&
        static_cast<SVGElement*>(previous)->IsValid()) {
      return true;
    }
  }
  return false;
}

}  // namespace

LayoutSVGTransformableContainer::LayoutSVGTransformableContainer(
    SVGGraphicsElement* element)
    : LayoutSVGTransformableContainer(element,
                                      SvgType::kTransformableContainer) {}

LayoutSVGTransformableContainer::LayoutSVGTransformableContainer(
    SVGGraphicsElement* element,
    SvgType type)
    : LayoutSVGContainer(element, type) {}

const char* LayoutSVGTransformableContainer::GetName() const {
  return "LayoutSVGTransformableContainer";
}

bool LayoutSVGTransformableContainer::HasAdditionalTransform() const {
  return !additional_translation_.IsZero();
}

bool LayoutSVGTransformableContainer::IsChildAllowed(
    LayoutObject* child,
    const ComputedStyle& style) const {
  Node* const child_node = child->GetNode();
  if (IsSVGElementNamed(GetElement(), u"switch")) {
    // Reject non-SVG/non-valid elements, and this child if it isn't the first
    // valid node.
    if (!IsSVGElement(child_node) ||
        !static_cast<SVGElement*>(child_node)->IsValid() ||
        HasValidPredecessor(*child_node)) {
      return false;
    }
  } else if (IsSVGElementNamed(GetElement(), u"a")) {
    // http://www.w3.org/2003/01/REC-SVG11-20030114-errata#linking-text-environment
    // The 'a' element may contain any element that its parent may contain,
    // except itself.
    if (IsSVGElementNamed(child_node, u"a")) {
      return false;
    }
    if (Parent() && Parent()->IsSVG()) {
      return Parent()->IsChildAllowed(child, style);
    }
  }
  return LayoutSVGContainer::IsChildAllowed(child, style);
}

AffineTransform LayoutSVGTransformableContainer::LocalToSVGParentTransform()
    const {
  return local_transform_;
}

AffineTransform LayoutSVGTransformableContainer::LocalSVGTransform() const {
  return local_transform_;
}

SVGTransformChange LayoutSVGTransformableContainer::UpdateLocalTransform(
    const gfx::RectF& reference_box) {
  // If we're the LayoutObject for a <use> element, this container needs to
  // respect the translations induced by their corresponding use elements x/y
  // attributes.
  if (IsSVGElementNamed(GetElement(), u"use")) {
    const ComputedStyle& style = Style();
    additional_translation_ = VectorForLengthPair(
        style.X(), style.Y(), SVGViewportResolver(this), style);
  }

  const SVGTransformChangeDetector change_detector(local_transform_);
  local_transform_ = transform_helper::ComputeTransform(*this, reference_box);
  local_transform_.Translate(additional_translation_.x(),
                             additional_translation_.y());
  return change_detector.ComputeChange(local_transform_);
}

void LayoutSVGTransformableContainer::StyleDidChange(
    const ComputedStyle* old_style,
    const ComputedStyle& new_style) {
  LayoutSVGContainer::StyleDidChange(old_style, new_style);

  // Check for changes to the 'x' or 'y' properties if this is a <use> element.
  if (old_style && IsSVGElementNamed(GetElement(), u"use") &&
      (old_style->X() != new_style.X() || old_style->Y() != new_style.Y())) {
    SetNeedsTransformUpdate();
  }

  SetTransformUsesReferenceBox(
      transform_helper::DependsOnReferenceBox(new_style));
}

}  // namespace mitto
