// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2004, 2005 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_transformable_container.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_transformable_container.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_TRANSFORMABLE_CONTAINER_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_TRANSFORMABLE_CONTAINER_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_container.h"

namespace mitto {

class SVGGraphicsElement;

// The box of a <g>, an <a> or a <switch>.
class LayoutSVGTransformableContainer : public LayoutSVGContainer {
 public:
  explicit LayoutSVGTransformableContainer(SVGGraphicsElement* element);

  const char* GetName() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
  AffineTransform LocalToSVGParentTransform() const override;
  AffineTransform LocalSVGTransform() const final;

  // Whether its content has another transform than the element's own. Blink's
  // asks for the x and y of a <use> too, which has no box yet.
  virtual bool HasAdditionalTransform() const;

 protected:
  LayoutSVGTransformableContainer(SVGGraphicsElement* element, SvgType type);

  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  SVGTransformChange UpdateLocalTransform(
      const gfx::RectF& reference_box) override;

  AffineTransform local_transform_;
};

template <>
struct DowncastTraits<LayoutSVGTransformableContainer> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGTransformableContainer();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_TRANSFORMABLE_CONTAINER_H_
