// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2009 Apple Inc. All rights reserved.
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

#include "mitto/layout/layout_replaced.h"

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/physical_size.h"

namespace mitto {

LayoutReplaced::LayoutReplaced(Node* node) : LayoutBox(node) {
  AddType(kReplaced);
}

const char* LayoutReplaced::GetName() const {
  return "LayoutReplaced";
}

bool LayoutReplaced::RespectsCSSOverflow() const {
  const Element* const element = GetElement();
  return element && element->IsReplacedElementRespectingCSSOverflow();
}

PhysicalNaturalSizingInfo LayoutReplaced::GetNaturalDimensions() const {
  return PhysicalNaturalSizingInfo::MakeFixed(PhysicalSize());
}

PhysicalNaturalSizingInfo LayoutReplaced::ComputeNaturalSizingInfo() const {
  DCHECK(!ShouldApplySizeContainment());
  return GetNaturalDimensions();
}

bool IsImage(const LayoutObject& object) {
  const Node* const node = object.GetNode();
  if (!object.IsLayoutReplaced() || !node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  return element.HasHTMLTagName(u"img") || element.HasHTMLTagName(u"input") ||
         element.HasHTMLTagName(u"video") || element.HasHTMLTagName(u"audio");
}

}  // namespace mitto
