// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
// A box with a width, a height and a place: every box of the tree but the
// inline ones. What layout makes of it is not here yet.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box.h
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc

#ifndef MITTO_LAYOUT_LAYOUT_BOX_H_
#define MITTO_LAYOUT_LAYOUT_BOX_H_

#include "mitto/layout/layout_box_model_object.h"

namespace mitto {

class LayoutBox : public LayoutBoxModelObject {
 public:
  explicit LayoutBox(Node* node);

  // Whether its writing mode is another one than its parent's.
  bool IsWritingModeRoot() const;

  bool IsFlexItem() const {
    return !IsInline() && !IsOutOfFlowPositioned() && Parent() &&
           Parent()->IsFlexibleBox();
  }
  bool IsGridItem() const { return Parent() && Parent()->IsLayoutGrid(); }

  // A new anonymous box of its class in one of `parent`'s style. Only for the
  // classes that may be anonymous.
  virtual LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const;

 protected:
  void StyleWillChange(const ComputedStyle* old_style,
                       const ComputedStyle& new_style) override;
  void UpdateFromStyle() override;

 private:
  bool ShouldBeHandledAsFloating(const ComputedStyle& style) const;
};

template <>
struct DowncastTraits<LayoutBox> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsBox(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_BOX_H_
