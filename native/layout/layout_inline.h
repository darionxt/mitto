// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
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
// An inline box: the box of an element in a line, which has one for each line
// that its content is in. A block-level child goes into an anonymous block in
// it, which splits the lines that the box is in.
//
// Upstream: third_party/blink/renderer/core/layout/layout_inline.h
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc

#ifndef MITTO_LAYOUT_LAYOUT_INLINE_H_
#define MITTO_LAYOUT_LAYOUT_INLINE_H_

#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object_child_list.h"

namespace mitto {

class LayoutBlockFlow;

class LayoutInline : public LayoutBoxModelObject {
 public:
  explicit LayoutInline(Node* node);

  static LayoutInline* CreateAnonymous(
      Document& document,
      scoped_refptr<const ComputedStyle> style);

  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;

  LayoutObject* FirstChild() const { return children_.FirstChild(); }
  LayoutObject* LastChild() const { return children_.LastChild(); }
  // FirstChild() and LastChild() do without the virtual calls.
  void SlowFirstChild() const = delete;
  void SlowLastChild() const = delete;

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;

  // Whether it has a fragment of its own in each line. The others are only as
  // large as the texts in them, whose fragments tell where they are.
  bool ShouldCreateBoxFragment() const { return should_create_box_fragment_; }
  void SetShouldCreateBoxFragment() { should_create_box_fragment_ = true; }
  // Finds out again as it goes into the lines of a block. The content and the
  // boxes around it may ask for a fragment too.
  void UpdateShouldCreateBoxFragment();
  void MarkMayContainAnchor() final;

  // The fragment items of the lines that hold it.
  bool HasInlineFragments() const final;
  uint32_t FirstInlineFragmentItemIndex() const final;
  void ClearFirstInlineFragmentItemIndex() final;
  void SetFirstInlineFragmentItemIndex(uint32_t) final;

  // The union of the rects of its fragment items, or of those of its
  // descendants where it has none of its own, in the fragment of the block
  // that holds its lines.
  PhysicalRect PhysicalLinesBoundingBox() const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  bool ShouldBeHandledAsInline(const ComputedStyle& style) const override;
  bool AnonymousHasStylePropagationOverride() const final;
  LayoutBox* CreateAnonymousBoxToSplit(
      const LayoutBox* box_to_split) const final;

 private:
  LayoutObjectChildList* VirtualChildren() final;
  const LayoutObjectChildList* VirtualChildren() const final;

  void AddChildAsBlockInInline(LayoutObject* new_child,
                               LayoutObject* before_child);
  LayoutBlockFlow* CreateAnonymousContainerForBlockChildren() const;

  bool ComputeInitialShouldCreateBoxFragment() const;

  LayoutObjectChildList children_;
  uint32_t first_fragment_item_index_ = 0u;
  bool should_create_box_fragment_ = false;
};

template <>
struct DowncastTraits<LayoutInline> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutInline();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_INLINE_H_
