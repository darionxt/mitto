// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
// Copyright (C) 2006 Apple Computer Inc.
// Copyright (C) 2006 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_INLINE_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_INLINE_H_

#include <vector>

#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class SVGGraphicsElement;

// The box of an <a> in a <text>, and with LayoutSVGTSpan that of a <tspan>.
class LayoutSVGInline : public LayoutInline {
 public:
  explicit LayoutSVGInline(SVGGraphicsElement* element);

  void InvalidateObjectBoundingBox() { needs_update_bounding_box_ = true; }

  // The bounds with the stroke of each of its fragments, or else those of all,
  // as Blink's QuadsInAncestorInternal() has them before it maps them.
  std::vector<gfx::RectF> DecoratedFragmentBounds() const;

  // LayoutObject:
  const char* GetName() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
  void AddChild(LayoutObject* child,
                LayoutObject* before_child = nullptr) final;
  void RemoveChild(LayoutObject* child) final;
  gfx::RectF ObjectBoundingBox() const final;
  gfx::RectF DecoratedBoundingBox() const final;

 protected:
  LayoutSVGInline(SVGGraphicsElement* element, SvgType type);

 private:
  // Return true if this can have an object bounding box.
  // bounding_box_ can be dirty even if this flag is true.
  bool IsObjectBoundingBoxValid() const;

  // `bounding_box_` and `needs_update_bounding_box_` are mutable for
  // on-demand computation of bounding_box_.
  mutable gfx::RectF bounding_box_;
  // True if we need to update bounding_box_.
  mutable bool needs_update_bounding_box_ = true;
};

template <>
struct DowncastTraits<LayoutSVGInline> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGInline();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_INLINE_H_
