// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Google, Inc.  All rights reserved.
// Copyright (C) 2009 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root.h

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_ROOT_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_ROOT_H_

#include <optional>

#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_phase.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/svg/svg_content_container.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutEmbeddedObject;
class SVGSVGElement;
enum class SVGTransformChange;

// The box of an outermost <svg>: a replaced element to the boxes around it, and
// the viewport of those in it.
class LayoutSVGRoot final : public LayoutReplaced {
 public:
  explicit LayoutSVGRoot(SVGSVGElement* element);
  ~LayoutSVGRoot() override;
  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;

  // Lays out the boxes in it, for the content box that it is about to get.
  void LayoutRoot(const PhysicalRect& content_rect);

  // The natural size that its element says, without its zoom.
  NaturalSizingInfo UnscaledNaturalSizingInfo() const;
  // Whether it is that of the SVG document in the frame of an <object> or an
  // <embed>, which takes that size, and which it fills.
  bool IsEmbeddedThroughFrameContainingSVGDocument() const;

  // Something that its natural size goes by has changed.
  void IntrinsicSizingInfoChanged();
  PhysicalNaturalSizingInfo GetNaturalDimensions() const override;

  LayoutObject* FirstChild() const { return content_.Children().FirstChild(); }
  LayoutObject* LastChild() const { return content_.Children().LastChild(); }
  LayoutObjectChildList* VirtualChildren() override;
  const LayoutObjectChildList* VirtualChildren() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
  void RemoveChild(LayoutObject* child) override;

  // Maps local SVG viewport coordinates to local CSS box coordinates.
  const AffineTransform& LocalToBorderBoxTransform() const {
    return local_to_border_box_transform_;
  }
  AffineTransform LocalToSVGParentTransform() const override;
  void SetNeedsTransformUpdate() override;
  gfx::RectF ViewBoxRect() const;
  gfx::SizeF ViewportSize() const;

  gfx::RectF ObjectBoundingBox() const override;
  gfx::RectF DecoratedBoundingBox() const override;

  OverflowClipAxes GetOverflowClipAxes() const override;

  // Hit tests the boxes in it, at a location in the coordinates that
  // `accumulated_offset` is the place of its border box in.
  bool HitTestChildren(HitTestResult& result,
                       const HitTestLocation& hit_test_location,
                       const PhysicalOffset& accumulated_offset,
                       HitTestPhase phase) const;
  // The same at a location in the coordinates in it.
  void IntersectChildren(HitTestResult& result,
                         const HitTestLocation& location) const;

 protected:
  bool ShouldApplyObjectViewBox() const override;
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  SVGSVGElement& GetSVGElement() const;
  // The box of the <object> or the <embed> whose frame shows its SVG document,
  // or null for none.
  LayoutEmbeddedObject* BoxAroundSVGDocument() const;
  bool IntrinsicSizeIsFontMetricsDependent() const;
  bool StyleChangeAffectsIntrinsicSize(const ComputedStyle& old_style) const;
  SVGTransformChange BuildLocalToBorderBoxTransform(
      const PhysicalRect& content_rect);

  SVGContentContainer content_;
  AffineTransform local_to_border_box_transform_;
  // The new size of the content box, while the boxes in it are laid out.
  std::optional<PhysicalSize> new_content_size_;
};

template <>
struct DowncastTraits<LayoutSVGRoot> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGRoot();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_ROOT_H_
