// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Google, Inc.  All rights reserved.
// Copyright (C) 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_container.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_container.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_CONTAINER_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_CONTAINER_H_

#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_model_object.h"
#include "mitto/layout/svg/svg_content_container.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class SVGElement;
enum class SVGTransformChange;

class LayoutSVGContainer : public LayoutSVGModelObject {
 public:
  LayoutSVGContainer(SVGElement* element, SvgType type);
  ~LayoutSVGContainer() override;
  void Trace(cppgc::Visitor* visitor) const override;

  LayoutObject* FirstChild() const { return content_.Children().FirstChild(); }
  LayoutObject* LastChild() const { return content_.Children().LastChild(); }
  LayoutObjectChildList* VirtualChildren() final;
  const LayoutObjectChildList* VirtualChildren() const final;
  void RemoveChild(LayoutObject* child) final;

  bool IsObjectBoundingBoxValid() const {
    return content_.ObjectBoundingBoxValid();
  }

  void SetNeedsTransformUpdate() override;
  gfx::RectF ObjectBoundingBox() const final;
  gfx::RectF StrokeBoundingBox() const final;
  gfx::RectF DecoratedBoundingBox() const final;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) override;
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& accumulated_offset,
                   HitTestPhase phase) override;

 protected:
  SVGContentContainer& Content() { return content_; }
  const SVGContentContainer& Content() const { return content_; }

  void SetTransformUsesReferenceBox(bool transform_uses_reference_box) {
    transform_uses_reference_box_ = transform_uses_reference_box;
  }

  // Called during layout to update the local transform.
  virtual SVGTransformChange UpdateLocalTransform(
      const gfx::RectF& reference_box);

 private:
  // Updates the transform after the contents' layout. Returns true if
  // boundaries needs to be propagated (because of a change to the transform).
  bool UpdateAfterSVGLayout(const SVGLayoutInfo& layout_info,
                            SVGTransformChange transform_change,
                            bool bbox_changed);

  SVGContentContainer content_;
  // True if the local transform of this object is not up-to-date.
  bool needs_transform_update_ : 1 = true;
  // The transform applied to the object depends on the reference box (i.e
  // translate(50%, 50%) or similar).
  bool transform_uses_reference_box_ : 1 = false;
};

template <>
struct DowncastTraits<LayoutSVGContainer> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGContainer();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_CONTAINER_H_
