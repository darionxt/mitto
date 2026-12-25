// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// A LayoutObject with margins, borders and padding: a box, or an inline box,
// which has one box per line. It is what may be positioned, and what hands its
// children over to another as anonymous boxes come and go.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.h

#ifndef MITTO_LAYOUT_LAYOUT_BOX_MODEL_OBJECT_H_
#define MITTO_LAYOUT_LAYOUT_BOX_MODEL_OBJECT_H_

#include <memory>

#include "mitto/layout/layout_object.h"

namespace mitto {

class StickyPosition;

class LayoutBoxModelObject : public LayoutObject {
 public:
  explicit LayoutBoxModelObject(Node* node);
  ~LayoutBoxModelObject() override;

  // These move children to `to_box_model_object`, before `before_child` or
  // last for null. With `full_remove_insert` they are removed and added as any
  // other child is, else only the lists change.
  void MoveChildTo(LayoutBoxModelObject* to_box_model_object,
                   LayoutObject* child,
                   LayoutObject* before_child,
                   bool full_remove_insert);
  void MoveAllChildrenTo(LayoutBoxModelObject* to_box_model_object,
                         LayoutObject* before_child,
                         bool full_remove_insert);
  // The children from `start_child` up to and without `end_child`.
  void MoveChildrenTo(LayoutBoxModelObject* to_box_model_object,
                      LayoutObject* start_child,
                      LayoutObject* end_child,
                      LayoutObject* before_child,
                      bool full_remove_insert);

  // Splits the anonymous boxes between this one and `before_child`, so that a
  // child can go between what they hold before it and the rest. Returns the
  // child of this box that `before_child` is or is in then.
  LayoutObject* SplitAnonymousBoxesAroundChild(LayoutObject* before_child);

  // Makes one box of two anonymous siblings where CanMergeWith() holds.
  static void AttemptToMerge(LayoutBoxModelObject* prev,
                             LayoutBoxModelObject* next);
  virtual bool CanMergeWith(const LayoutBoxModelObject& other) const;

  // Where a sticky box is kept, or null for one that `position: sticky` does
  // not hold anywhere. UpdateStickyPosition() finds it after a layout, when
  // the containers of the box have theirs.
  const StickyPosition* GetStickyPosition() const {
    return sticky_position_.get();
  }
  void UpdateStickyPosition();

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

  // Takes over from the style what it decides about the box itself.
  virtual void UpdateFromStyle();
  virtual bool ShouldBeHandledAsInline(const ComputedStyle& style) const;

  // An anonymous box as `box_to_split`, which holds what follows the split.
  virtual LayoutBox* CreateAnonymousBoxToSplit(
      const LayoutBox* box_to_split) const;

 private:
  // Marks the positioned boxes inside that another box holds now, after a
  // change of the style, with what this one could hold before.
  void UpdatePositionedObjects(bool could_contain_fixed,
                               bool could_contain_absolute);

  std::unique_ptr<StickyPosition> sticky_position_;
};

template <>
struct DowncastTraits<LayoutBoxModelObject> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsBoxModelObject();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_BOX_MODEL_OBJECT_H_
