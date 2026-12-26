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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_block.cc

#include "mitto/layout/svg/layout_svg_block.h"

#include "base/notreached.h"
#include "mitto/dom/svg_element.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

LayoutSVGBlock::LayoutSVGBlock(SVGElement* element, SvgType type)
    : LayoutBlockFlow(element) {
  SetSvgType(type);
}

SVGElement* LayoutSVGBlock::GetElement() const {
  return static_cast<SVGElement*>(GetNode());
}

AffineTransform LayoutSVGBlock::LocalToSVGParentTransform() const {
  return local_transform_;
}

AffineTransform LayoutSVGBlock::LocalSVGTransform() const {
  return local_transform_;
}

void LayoutSVGBlock::SetNeedsTransformUpdate() {
  needs_transform_update_ = true;
}

bool LayoutSVGBlock::ShouldBeHandledAsFloating(const ComputedStyle&) const {
  return false;
}

bool LayoutSVGBlock::CheckForImplicitTransformChange(
    const SVGLayoutInfo& layout_info,
    bool bbox_changed) const {
  // If the transform is relative to the reference box, check relevant
  // conditions to see if we need to recompute the transform.
  switch (Style().TransformBox()) {
    case ETransformBox::kViewBox:
      return layout_info.viewport_changed;
    case ETransformBox::kFillBox:
    case ETransformBox::kContentBox:
    case ETransformBox::kStrokeBox:
    case ETransformBox::kBorderBox:
      return bbox_changed;
  }
  NOTREACHED();
}

void LayoutSVGBlock::UpdateTransformBeforeLayout() {
  if (!needs_transform_update_) {
    return;
  }
  local_transform_ = transform_helper::ComputeTransform(*this, gfx::RectF());
}

bool LayoutSVGBlock::UpdateTransformAfterLayout(
    const SVGLayoutInfo& layout_info,
    bool bounds_changed) {
  // If our transform depends on the reference box, we need to check if it needs
  // to be updated.
  if (!needs_transform_update_ && transform_uses_reference_box_) {
    needs_transform_update_ =
        CheckForImplicitTransformChange(layout_info, bounds_changed);
  }
  if (!needs_transform_update_) {
    return false;
  }
  local_transform_ = transform_helper::ComputeTransform(
      *this, transform_helper::ComputeReferenceBox(*this));
  needs_transform_update_ = false;
  return true;
}

void LayoutSVGBlock::StyleDidChange(const ComputedStyle* old_style,
                                    const ComputedStyle& new_style) {
  LayoutBlockFlow::StyleDidChange(old_style, new_style);
  transform_uses_reference_box_ =
      transform_helper::DependsOnReferenceBox(new_style);
  // Blink tells a transform that changed from the rest of the style.
  if (old_style && SelfNeedsFullLayout()) {
    SetNeedsTransformUpdate();
  }
}

}  // namespace mitto
