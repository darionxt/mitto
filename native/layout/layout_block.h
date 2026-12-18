// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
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
// A box that may hold any other, where all of its children are boxes: what a
// block container, a flex container, a grid and the parts of a table share.
// Inline children go into anonymous blocks.
//
// Upstream: third_party/blink/renderer/core/layout/layout_block.h
// Upstream: third_party/blink/renderer/core/layout/layout_block.cc

#ifndef MITTO_LAYOUT_LAYOUT_BLOCK_H_
#define MITTO_LAYOUT_LAYOUT_BLOCK_H_

#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object_child_list.h"

namespace mitto {

class LayoutBlock : public LayoutBox {
 public:
  explicit LayoutBlock(Node* node);

  void Trace(cppgc::Visitor* visitor) const override;

  LayoutObject* FirstChild() const { return children_.FirstChild(); }
  LayoutObject* LastChild() const { return children_.LastChild(); }
  // FirstChild() and LastChild() do without the virtual calls.
  void SlowFirstChild() const = delete;
  void SlowLastChild() const = delete;

  LayoutObjectChildList* Children() { return &children_; }

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;

  // A new anonymous box in `parent`, of the class that `display` has where it
  // is one of a flex container or a grid, and else a block container.
  bool HasLineIfEmpty() const override;

  static LayoutBlock* CreateAnonymousWithParentAndDisplay(
      const LayoutObject* parent,
      EDisplay display);
  LayoutBlock* CreateAnonymousBlock() const {
    return CreateAnonymousWithParentAndDisplay(this, EDisplay::kBlock);
  }
  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

  bool RespectsCSSOverflow() const override;

 private:
  LayoutObjectChildList* VirtualChildren() final;
  const LayoutObjectChildList* VirtualChildren() const final;

  void AddChildBeforeDescendant(LayoutObject* new_child,
                                LayoutObject* before_descendant);

  LayoutObjectChildList children_;
};

template <>
struct DowncastTraits<LayoutBlock> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutBlock();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_BLOCK_H_
