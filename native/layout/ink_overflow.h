// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How far what a box, a line or a text paints goes beyond it: its glyphs, its
// shadows, its outline, and what is in it.
//
// Upstream: third_party/blink/renderer/core/layout/ink_overflow.cc
// Upstream: third_party/blink/renderer/core/layout/ink_overflow.h
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc
// Upstream: third_party/blink/renderer/core/paint/outline_painter.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#ifndef MITTO_LAYOUT_INK_OVERFLOW_H_
#define MITTO_LAYOUT_INK_OVERFLOW_H_

#include <stddef.h>

#include "mitto/layout/geometry/physical_rect.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class FragmentItem;
class InlineCursor;
class LayoutBox;
class LayoutInline;
class LayoutReplaced;
class PhysicalBoxFragment;

// Blink works the ink overflow of every box out before it paints, and keeps it
// with the fragments. A Page paints nothing, so this works out what something
// asks for, with all that is in it, and keeps it for the next question. It
// lives while no layout and no style changes.
//
// What has a layer of its own that paints itself is not in the ink overflow of
// what is around it.
class InkOverflow {
  CPPGC_STACK_ALLOCATED();

 public:
  InkOverflow();
  InkOverflow(const InkOverflow&) = delete;
  InkOverflow& operator=(const InkOverflow&) = delete;
  ~InkOverflow();

  // LayoutBox::VisualOverflowRect(), in the coordinates of `box`, with the
  // fragments of a box that breaks put together again.
  PhysicalRect VisualOverflowRect(const LayoutBox& box);
  // LayoutInline::VisualOverflowRect(), in the coordinates of the block that
  // holds the lines of `inline_box`.
  PhysicalRect VisualOverflowRect(const LayoutInline& inline_box);

  // PhysicalBoxFragment::InkOverflowRect(), in the coordinates of `fragment`.
  PhysicalRect InkOverflowRect(const PhysicalBoxFragment& fragment);
  // FragmentItem::InkOverflowRect(), of the item that `cursor` is at, in the
  // coordinates of the item.
  PhysicalRect InkOverflowRect(const InlineCursor& cursor);

  // How many fragments and items this has worked out.
  size_t size() const { return fragments_.size() + items_.size(); }

 private:
  struct Rects {
    // Where the box itself paints, which holds its border box.
    PhysicalRect self;
    // Where what is in it does, clipped by nothing. Empty for nothing.
    PhysicalRect contents;
  };

  const Rects& RectsOf(const PhysicalBoxFragment& fragment);
  // PhysicalBoxFragment::RecalcContentsInkOverflow().
  PhysicalRect ComputeContents(const PhysicalBoxFragment& fragment);
  // PhysicalBoxFragment::ComputeSelfInkOverflow().
  PhysicalRect ComputeSelf(const PhysicalBoxFragment& fragment);
  // LayoutReplaced::RecalcVisualOverflow().
  Rects ComputeReplaced(const LayoutReplaced& box);

  // FragmentItem::RecalcInkOverflowForCursor(): that of the items from `cursor`
  // on, in the coordinates of the fragment that holds the lines.
  PhysicalRect ComputeItems(InlineCursor cursor);
  // FragmentItem::RecalcInkOverflowForDescendantsOf(), in the coordinates of
  // the item that `cursor` is at.
  PhysicalRect ComputeDescendants(const InlineCursor& cursor);

  // Nothing here keeps the fragments, which the document does. An inline box
  // has its rects here, and a line or a text among the items.
  absl::flat_hash_map<const PhysicalBoxFragment*, Rects> fragments_;
  absl::flat_hash_map<const FragmentItem*, PhysicalRect> items_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INK_OVERFLOW_H_
