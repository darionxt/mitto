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

#include "mitto/layout/svg/layout_svg_hidden_container.h"

#include "base/check.h"
#include "mitto/dom/svg_element.h"

namespace mitto {

LayoutSVGHiddenContainer::LayoutSVGHiddenContainer(SVGElement* element)
    : LayoutSVGContainer(element, SvgType::kHiddenContainer) {}

const char* LayoutSVGHiddenContainer::GetName() const {
  return "LayoutSVGHiddenContainer";
}

void LayoutSVGHiddenContainer::SetNeedsTransformUpdate() {}

SVGLayoutResult LayoutSVGHiddenContainer::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  DCHECK(NeedsLayout());

  SVGLayoutInfo child_layout_info = layout_info;
  child_layout_info.force_layout = SelfNeedsFullLayout();

  const SVGLayoutResult content_result = Content().Layout(child_layout_info);
  const bool has_viewport_dependence = content_result.has_viewport_dependence ||
                                       GetElement()->SelfHasRelativeLengths();
  ClearNeedsLayout();
  return {.bounds_changed = false,
          .has_viewport_dependence = has_viewport_dependence};
}

bool LayoutSVGHiddenContainer::NodeAtPoint(
    HitTestResult& result,
    const HitTestLocation& hit_test_location,
    const PhysicalOffset& accumulated_offset,
    HitTestPhase phase) {
  return false;
}

}  // namespace mitto
