// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_block.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_block.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_BLOCK_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_BLOCK_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/svg/svg_layout_info.h"

namespace mitto {

class SVGElement;

// A common class of SVG objects that delegate layout to LayoutBlockFlow. It has
// two coordinate spaces:
// - local SVG coordinate space: similar to LayoutSVGModelObject, the space
//   that LocalSVGTransform() applies.
// - local HTML coordinate space: defined by the box's rect as if the local SVG
//   coordinate space created a containing block.
class LayoutSVGBlock : public LayoutBlockFlow {
 public:
  LayoutSVGBlock(SVGElement* element, SvgType type);

  AffineTransform LocalToSVGParentTransform() const override;
  AffineTransform LocalSVGTransform() const final;
  void SetNeedsTransformUpdate() final;

  // Hides LayoutObject's: each is of an element of SVG.
  SVGElement* GetElement() const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  bool ShouldBeHandledAsFloating(const ComputedStyle& style) const override;

  // Gives it the transform that it has by an empty reference box, as its bounds
  // are not known yet.
  void UpdateTransformBeforeLayout();
  // Whether it computed the transform again.
  bool UpdateTransformAfterLayout(const SVGLayoutInfo& layout_info,
                                  bool bounds_changed);

  bool NeedsTransformUpdate() const { return needs_transform_update_; }
  bool TransformUsesReferenceBox() const {
    return transform_uses_reference_box_;
  }

 private:
  bool CheckForImplicitTransformChange(const SVGLayoutInfo& layout_info,
                                       bool bbox_changed) const;

  AffineTransform local_transform_;
  // True if `local_transform_` is not up-to-date.
  bool needs_transform_update_ : 1 = true;
  // The transform applied to the object depends on the reference box (i.e
  // translate(50%, 50%) or similar).
  bool transform_uses_reference_box_ : 1 = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_BLOCK_H_
