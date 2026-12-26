// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2005, 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Jeff Schiller <codedread@gmail.com>
// Copyright (C) 2011 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2011 University of Szeged
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) 2005 Eric Seidel <eric@webkit.org>
// Copyright (C) 2006 Apple Computer, Inc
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

#include "mitto/layout/svg/layout_svg_path.h"

#include "base/memory/values_equivalent.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/geometry/path.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LayoutSVGPath::LayoutSVGPath(SVGGeometryElement* element)
    : LayoutSVGShape(element) {}

const char* LayoutSVGPath::GetName() const {
  return "LayoutSVGPath";
}

void LayoutSVGPath::StyleDidChange(const ComputedStyle* old_style,
                                   const ComputedStyle& new_style) {
  LayoutSVGShape::StyleDidChange(old_style, new_style);
  if (old_style && !base::ValuesEquivalent(old_style->D(), new_style.D())) {
    SetNeedsShapeUpdate();
  }
}

gfx::RectF LayoutSVGPath::UpdateShapeFromElement() {
  const Path& path = CreatePath();
  if (path.IsEmpty()) {
    SetGeometryType(GeometryType::kEmpty);
  } else {
    SetGeometryType(path.IsLine() ? GeometryType::kLine : GeometryType::kPath);
  }
  SetGeometryDependsOnViewport(GetGeometryElement().PathDependsOnViewport());
  return path.TightBoundingRect();
}

}  // namespace mitto
