// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline.cc

#include "mitto/layout/svg/layout_svg_inline.h"

#include <optional>

#include "mitto/dom/node.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/svg_layout_support.h"

namespace mitto {

namespace {

// The bounds of the texts at `cursor` and in the box there, or nullopt if there
// are none.
std::optional<gfx::RectF> ObjectBoundingBoxAt(const InlineCursor& cursor) {
  if (cursor.CurrentItem()->IsSvgText()) {
    return cursor.CurrentItem()->ObjectBoundingBox();
  }
  std::optional<gfx::RectF> bounds;
  InlineCursor descendants = cursor.CursorForDescendants();
  for (; descendants; descendants.MoveToNext()) {
    const FragmentItem& item = *descendants.CurrentItem();
    if (item.IsSvgText()) {
      if (!bounds) {
        bounds.emplace();
      }
      bounds->Union(item.ObjectBoundingBox());
    }
  }
  return bounds;
}

}  // namespace

LayoutSVGInline::LayoutSVGInline(SVGGraphicsElement* element)
    : LayoutSVGInline(element, SvgType::kInline) {}

LayoutSVGInline::LayoutSVGInline(SVGGraphicsElement* element, SvgType type)
    : LayoutInline(element) {
  SetSvgType(type);
}

const char* LayoutSVGInline::GetName() const {
  return "LayoutSVGInline";
}

bool LayoutSVGInline::IsChildAllowed(LayoutObject* child,
                                     const ComputedStyle& style) const {
  if (child->IsText()) {
    return svg_layout_support::IsLayoutableTextNode(*child);
  }

  if (IsSVGElementNamed(GetNode(), u"a")) {
    // Disallow direct descendant 'a'.
    if (IsSVGElementNamed(child->GetNode(), u"a")) {
      return false;
    }
    // https://svgwg.org/svg2-draft/linking.html#AElement
    // any element or text allowed by its parent's content model, ...
    if (Parent() && !Parent()->IsChildAllowed(child, style)) {
      return false;
    }
  }

  return child->IsSVGInline() && LayoutInline::IsChildAllowed(child, style);
}

bool LayoutSVGInline::IsObjectBoundingBoxValid() const {
  if (!IsInInlineFormattingContext()) {
    return false;
  }
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(*this);
  return cursor.IsNotNull();
}

gfx::RectF LayoutSVGInline::ObjectBoundingBox() const {
  if (needs_update_bounding_box_) {
    needs_update_bounding_box_ = false;
    bounding_box_ = gfx::RectF();
    if (IsInInlineFormattingContext()) {
      InlineCursor cursor;
      cursor.MoveToIncludingCulledInline(*this);
      for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
        if (const std::optional<gfx::RectF> bounds =
                ObjectBoundingBoxAt(cursor)) {
          bounding_box_.Union(*bounds);
        }
      }
    }
  }
  return bounding_box_;
}

gfx::RectF LayoutSVGInline::DecoratedBoundingBox() const {
  if (!IsObjectBoundingBoxValid()) {
    return gfx::RectF();
  }
  return svg_layout_support::ExtendTextBBoxWithStroke(*this,
                                                      ObjectBoundingBox());
}

std::vector<gfx::RectF> LayoutSVGInline::DecoratedFragmentBounds() const {
  std::vector<gfx::RectF> rects;
  if (IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveToIncludingCulledInline(*this);
    for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
      if (const std::optional<gfx::RectF> bounds =
              ObjectBoundingBoxAt(cursor)) {
        rects.push_back(
            svg_layout_support::ExtendTextBBoxWithStroke(*this, *bounds));
      }
    }
  }
  if (rects.empty() && IsObjectBoundingBoxValid()) {
    rects.push_back(DecoratedBoundingBox());
  }
  return rects;
}

void LayoutSVGInline::AddChild(LayoutObject* child,
                               LayoutObject* before_child) {
  LayoutInline::AddChild(child, before_child);
  LayoutSVGText::NotifySubtreeStructureChanged(this);
}

void LayoutSVGInline::RemoveChild(LayoutObject* child) {
  LayoutSVGText::NotifySubtreeStructureChanged(this);
  LayoutInline::RemoveChild(child);
}

}  // namespace mitto
