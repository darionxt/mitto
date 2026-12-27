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
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_hidden_container.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_hidden_container.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_HIDDEN_CONTAINER_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_HIDDEN_CONTAINER_H_

#include "base/auto_reset.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_container.h"

namespace mitto {

class HitTestLocation;
class HitTestResult;
class SVGElement;

// This class is for containers which are never drawn, but do need to support
// style <defs>, <linearGradient>, <radialGradient> are all good examples.
// Blink has classes on it for what other elements refer to, such as a
// <clipPath>, which paint alone and hit tests go by.
class LayoutSVGHiddenContainer final : public LayoutSVGContainer {
 public:
  explicit LayoutSVGHiddenContainer(SVGElement* element);

  const char* GetName() const override;
  void SetNeedsTransformUpdate() override;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) override;
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& accumulated_offset,
                   HitTestPhase phase) override;

  // Of a resource: whether its contents are being asked, which must not ask it
  // again. Use() says so for as long as what it returns lives.
  bool IsInUse() const { return is_in_use_; }
  [[nodiscard]] base::AutoReset<bool> Use() const {
    return base::AutoReset<bool>(&is_in_use_, true);
  }

 private:
  mutable bool is_in_use_ = false;
};

template <>
struct DowncastTraits<LayoutSVGHiddenContainer> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGHiddenContainer();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_HIDDEN_CONTAINER_H_
