// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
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
// Which boxes and texts moved from one frame to the next, and what of that
// shows, for LayoutShiftTracker.
//
// Upstream: third_party/blink/renderer/core/paint/paint_invalidator.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.h
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.cc
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.h
// Upstream: third_party/blink/renderer/core/layout/layout_text.cc

#ifndef MITTO_LAYOUT_LAYOUT_SHIFTS_H_
#define MITTO_LAYOUT_LAYOUT_SHIFTS_H_

#include <stddef.h>

#include <optional>
#include <unordered_map>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class InkOverflow;
class LayoutObject;
class LayoutView;
class PaintProperties;

// Blink keeps with each box where it last painted it, and hands each that has a
// new layout to its LayoutShiftTracker as it goes over the boxes before a
// paint. A Page paints nothing, so this keeps those places in a list of its
// own, for the documents alone that something asks for shifts of.
//
// A box counts by its place in its layout shift root: the nearest box around it
// that is transformed by more than a 2D translation, clips what is in it,
// isolates it, or is sticky. How that one moves is told of that one.
class LayoutShifts {
  CPPGC_DISALLOW_NEW();

  // FragmentData, ObjectPaintProperties and the bits of LayoutObject that
  // shifts take: what a box was like at the last look.
  struct Place {
    CPPGC_DISALLOW_NEW();

   public:
    Place();
    Place(const Place&);
    Place& operator=(const Place&);
    ~Place();

    void Trace(cppgc::Visitor* visitor) const;

    cppgc::WeakMember<const LayoutObject> object;
    PhysicalOffset paint_offset;
    PhysicalSize size;
    PhysicalRect visual_overflow_rect;
    // LayoutText::PreviousLogicalStartingPoint(), nullopt for one that was not
    // looked at yet.
    std::optional<LogicalOffset> text_starting_point;
    std::optional<gfx::Vector2d> paint_offset_translation;
    // Of its transforms, if all are 2D translations.
    gfx::Vector2dF translation_2d;
    // ScrollTranslation(), and ScrollOrigin() where it has one.
    gfx::Vector2dF scroll_translation;
    gfx::Vector2dF scroll_origin;
    bool is_layout_shift_root = false;
    // Whether it clips or isolates what is in it, which makes it one.
    bool is_root_by_contents = false;
    // ShouldSkipNextLayoutShiftTracking().
    bool skips_next = true;
    // ShouldAssumePaintOffsetTranslationForLayoutShiftTracking().
    bool assumes_paint_offset_translation = false;
    // Whether it is of the box before `object`, in whose place that one is.
    bool is_of_old_box = false;
  };

 public:
  class Client {
   public:
    virtual ~Client() = default;

    // LayoutShiftTracker::ObjectShifted(): `object` moved by `distance`, of
    // which these parts of its old and its new place show in the view, and at
    // least one does.
    virtual void DidShift(const LayoutObject& object,
                          const gfx::RectF& visible_old_rect,
                          const gfx::RectF& visible_new_rect,
                          float distance) = 0;
  };

  // LayoutShiftTracker::ReattachHookScope: what the old box of a node was like
  // that gets another one in the same step.
  struct Geometry {
    PhysicalOffset paint_offset;
    PhysicalSize size;
    PhysicalRect visual_overflow_rect;
    bool has_paint_offset_translation = false;
  };

  LayoutShifts();
  LayoutShifts(const LayoutShifts&) = delete;
  LayoutShifts& operator=(const LayoutShifts&) = delete;
  ~LayoutShifts();

  void Trace(cppgc::Visitor* visitor) const;

  // Tells `client` of all that moved in the document of `view` since the last
  // look, in tree order. The first look tells of nothing.
  void Look(const LayoutView& view,
            PaintProperties& paint_properties,
            InkOverflow& ink_overflow,
            Client& client);

  // ReattachHookScope::NotifyDetach() and NotifyAttach(). nullopt for a box
  // that was not looked at.
  std::optional<Geometry> GeometryOf(const LayoutObject& object);
  void SetGeometry(const LayoutObject& new_object, const Geometry& geometry);

 private:
  class Walker;

  // In tree order, but for those of boxes made since, at the end.
  HeapValueVector<Place> places_;
  // Where each box was in the list when GeometryOf() was first asked since the
  // last look. The box may be gone meanwhile, and another one at its address.
  std::optional<std::unordered_map<const void*, size_t>> indexes_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_SHIFTS_H_
