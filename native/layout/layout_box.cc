// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2003, 2006, 2007 Apple Inc. All rights reserved.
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

#include "mitto/layout/layout_box.h"

#include "base/notreached.h"

namespace mitto {

LayoutBox::LayoutBox(Node* node) : LayoutBoxModelObject(node) {
  AddType(kBox);
}

bool LayoutBox::IsWritingModeRoot() const {
  return !Parent() ||
         Parent()->Style().GetWritingMode() != Style().GetWritingMode();
}

LayoutBox* LayoutBox::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  NOTREACHED();
}

void LayoutBox::StyleWillChange(const ComputedStyle* old_style,
                                const ComputedStyle& new_style) {
  // With another position, the box may have another container, and then the
  // old one needs a layout too.
  if (old_style && Parent() &&
      old_style->GetPosition() != new_style.GetPosition()) {
    MarkContainerChainForLayout();
  }
  LayoutBoxModelObject::StyleWillChange(old_style, new_style);
}

void LayoutBox::UpdateFromStyle() {
  LayoutBoxModelObject::UpdateFromStyle();
  SetFloating(ShouldBeHandledAsFloating(Style()));
}

bool LayoutBox::ShouldBeHandledAsFloating(const ComputedStyle& style) const {
  return style.IsFloating() &&
         ToPositionedState(style.GetPosition()) != kIsOutOfFlowPositioned &&
         !style.IsInsideDisplayIgnoringFloatingChildren();
}

}  // namespace mitto
