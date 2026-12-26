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

#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_container.h"

namespace mitto {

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
};

template <>
struct DowncastTraits<LayoutSVGHiddenContainer> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGHiddenContainer();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_HIDDEN_CONTAINER_H_
