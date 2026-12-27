// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2010 Patrick Gansterer <paroga@paroga.com>
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2007, 2008, 2009 Rob Buis <buis@kde.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_image.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_image.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_IMAGE_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_IMAGE_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/hit_test_phase.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_model_object.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class HitTestLocation;
class HitTestResult;
class LayoutImageResource;
class SVGImageElement;

// The box of an <image>.
class LayoutSVGImage final : public LayoutSVGModelObject {
 public:
  explicit LayoutSVGImage(SVGImageElement* element);
  ~LayoutSVGImage() override;
  void Trace(cppgc::Visitor* visitor) const override;

  LayoutImageResource* ImageResource() const { return image_resource_.Get(); }
  bool IsObjectBoundingBoxValid() const {
    return !object_bounding_box_.IsEmpty();
  }

  // LayoutObject:
  const char* GetName() const override;
  gfx::RectF ObjectBoundingBox() const override;
  gfx::RectF StrokeBoundingBox() const override;
  gfx::RectF DecoratedBoundingBox() const override;
  AffineTransform LocalToSVGParentTransform() const override;
  AffineTransform LocalSVGTransform() const override;
  void SetNeedsTransformUpdate() override;
  void ImageChanged() override;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) override;
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& accumulated_offset,
                   HitTestPhase phase) override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void WillBeDestroyed() override;

 private:
  bool UpdateBoundingBox();
  // Update LayoutObject state after layout has completed. Returns true if
  // boundaries needs to be propagated (because of a change to the transform).
  bool UpdateAfterSVGLayout(const SVGLayoutInfo& layout_info,
                            bool bounds_changed);
  gfx::SizeF CalculateObjectSize() const;

  // True if `local_transform_` is not up-to-date.
  bool needs_transform_update_ : 1 = true;
  // The transform applied to the object depends on the reference box (i.e
  // translate(50%, 50%) or similar).
  bool transform_uses_reference_box_ : 1 = false;
  AffineTransform local_transform_;
  gfx::RectF object_bounding_box_;
  cppgc::Member<LayoutImageResource> image_resource_;
};

template <>
struct DowncastTraits<LayoutSVGImage> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGImage();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_IMAGE_H_
