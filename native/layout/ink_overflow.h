// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// How far what a box, a line or a text paints goes beyond it: its glyphs, its
// shadows, its outline, and what is in it.
//
// Upstream: third_party/blink/renderer/core/layout/ink_overflow.cc
// Upstream: third_party/blink/renderer/core/layout/ink_overflow.h
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root.cc
// Upstream: third_party/blink/renderer/core/paint/outline_painter.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
// Upstream: third_party/blink/renderer/platform/graphics/paint/effect_paint_property_node.cc

#ifndef MITTO_LAYOUT_INK_OVERFLOW_H_
#define MITTO_LAYOUT_INK_OVERFLOW_H_

#include <stddef.h>

#include "mitto/layout/filter_rects.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class FragmentItem;
class InlineCursor;
class LayoutBox;
class LayoutBoxModelObject;
class LayoutInline;
class LayoutObject;
class LayoutReplaced;
class PaintLayer;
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

  // The self ink overflow of an item that is an inline box, without what is in
  // it, in the coordinates of the item.
  PhysicalRect SelfInkOverflowRect(const InlineCursor& cursor);

  // LayoutBoxModelObject's: either VisualOverflowRect(), and the same with what
  // the box's filters and its reflection make of it.
  PhysicalRect VisualOverflowRect(const LayoutBoxModelObject& object);
  PhysicalRect VisualOverflowRectIncludingFilters(
      const LayoutBoxModelObject& object);
  // What they make of `rect`, in the coordinates of `object`.
  PhysicalRect ApplyFiltersToRect(const LayoutBoxModelObject& object,
                                  const PhysicalRect& rect);

  // EffectPaintPropertyNode::MapRect(), of the effect of the filters and the
  // reflection of `object`, in its coordinates.
  gfx::RectF MapRectInEffect(const LayoutObject& object,
                             const gfx::RectF& rect);

  // How many fragments and items this has worked out.
  size_t size() const { return fragments_.size() + items_.size(); }

 private:
  struct Rects {
    // Where the box itself paints, which holds its border box.
    PhysicalRect self;
    // Where what is in it does, clipped by nothing. Empty for nothing.
    PhysicalRect contents;
  };

  Rects RectsOf(const PhysicalBoxFragment& fragment);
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

  // The layer of `object`, or null if it has none.
  const PaintLayer* LayerOf(const LayoutObject& object);
  // PaintLayer::LocalBoundingBoxIncludingSelfPaintingDescendants(), in the
  // coordinates of the layer's box.
  PhysicalRect LocalBoundingBox(const PaintLayer& layer);
  PhysicalRect LocalBoundingBoxIncludingSelfPaintingDescendants(
      const PaintLayer& layer);
  // PaintLayer::FilterReferenceBox(), empty for a layer whose filters move
  // nothing.
  gfx::RectF FilterReferenceBox(const PaintLayer& layer);
  // What `rect` of the layer covers in the coordinates of its box, with its
  // filters and its transform.
  PhysicalRect MapRect(const PaintLayer& layer, const PhysicalRect& rect);
  // What the FilterEffectBuilder for the filters of the layer is made with.
  FilterGeometry FilterGeometryOf(const PaintLayer& layer);
  // PaintLayer::MapRectForFilter().
  gfx::RectF MapRectForFilter(const PaintLayer& layer, const gfx::RectF& rect);

  // Nothing here keeps the fragments, which the document does. An inline box
  // has its rects here, and a line or a text among the items.
  absl::flat_hash_map<const PhysicalBoxFragment*, Rects> fragments_;
  absl::flat_hash_map<const FragmentItem*, PhysicalRect> items_;
  // Those of the views that LayerOf() has been asked about, which keep them.
  absl::flat_hash_map<const LayoutObject*, const PaintLayer*> layers_;
  absl::flat_hash_map<const PaintLayer*, gfx::RectF> reference_boxes_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INK_OVERFLOW_H_
