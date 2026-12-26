// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The hit test of a box's fragment, by the paint phases that Blink's
// BoxFragmentPainter paints it in, and the members of Blink's LayoutObject,
// LayoutBox, LayoutInline, FragmentItem and ComputedStyle that it reads, which
// are functions here, as nothing else needs them yet. Nothing paints.
//
// Upstream: third_party/blink/renderer/core/paint/box_fragment_painter.h
// Upstream: third_party/blink/renderer/core/paint/box_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/contoured_border_geometry.h
// Upstream: third_party/blink/renderer/core/paint/inline_box_fragment_painter.h
// Upstream: third_party/blink/renderer/core/paint/contoured_border_geometry.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.h
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_hot.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/layout/fragmentation_utils.cc
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.h
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc
// Upstream: third_party/blink/renderer/core/layout/physical_fragment.h
// Upstream: third_party/blink/renderer/core/style/computed_style.h

#ifndef MITTO_LAYOUT_BOX_FRAGMENT_PAINTER_H_
#define MITTO_LAYOUT_BOX_FRAGMENT_PAINTER_H_

#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_phase.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ComputedStyle;
class HitTestLocation;
class HitTestResult;
class LayoutBox;
class FragmentItem;
class FragmentItems;
class InlineBackwardCursor;
class InlineCursor;
class LayoutInline;
class LayoutObject;
class Node;
class PaintLayer;
class PhysicalBoxFragment;
class PhysicalFragment;
class PhysicalLineBoxFragment;

// ComputedStyle::HasBorderRadius(): whether `style` rounds a corner, which a
// border-shape leaves to its shapes.
bool HasBorderRadius(const ComputedStyle& style);

// ContouredBorderGeometry::ContouredBorder(), PixelSnappedContouredBorder() and
// PixelSnappedContouredInnerBorder(): the border box of a box at `border_rect`,
// that box and the inside of its borders snapped to pixels, with the radii of
// the corners that `style` rounds. A part of an inline box has a round corner
// only between two sides that it includes, and the inside of borders is of a
// box with all its sides, as one of one fragment has them. A corner shape other
// than round or square has the curve of round.
FloatRoundedRect RoundedBorder(const ComputedStyle& style,
                               const PhysicalRect& border_rect);
FloatRoundedRect PixelSnappedRoundedBorder(
    const ComputedStyle& style,
    const PhysicalRect& border_rect,
    PhysicalBoxSides sides_to_include = PhysicalBoxSides());
FloatRoundedRect PixelSnappedRoundedInnerBorder(
    const ComputedStyle& style,
    const PhysicalRect& border_rect);

// LayoutObject::NodeForHitTest() and PhysicalFragment::NodeForHitTest(): the
// node that a hit on `object` hits, which is the pseudo-element of an
// anonymous box of generated content, and the inline box of the anonymous
// block that holds blocks in it.
Node* NodeForHitTest(const LayoutObject& object);
Node* NodeForHitTest(const PhysicalFragment& fragment);

// LayoutObject::UpdateHitTestResult(), LayoutInline's and LayoutView's: sets
// the node that `point` in `object` hits, unless `result` has one, which for an
// inline box is its own node and for the view is the document element.
void UpdateHitTestResult(const LayoutObject& object,
                         HitTestResult& result,
                         const PhysicalOffset& point);

// LayoutBox::HitTestOverflowControl(): whether the location hits a scrollbar
// or the resizer of `box`, whose border box is at `adjusted_location`, which
// hits the box. Returns whether the hit test is to stop.
bool HitTestOverflowControl(const LayoutBox& box,
                            HitTestResult& result,
                            const HitTestLocation& hit_test_location,
                            const PhysicalOffset& adjusted_location);

// PhysicalBoxFragment::MayIntersect() and LayoutBox::MayIntersect(): whether
// BoxFragmentPainter::NodeAtPoint() may find a hit in `fragment` at
// `accumulated_offset`, which its callers ask first. It is also what keeps a
// layer's own clip in the background phase, for which a layer clips only as
// those around it do. What may overflow a box is anywhere that the box does not
// clip, as Blink's visual overflow rect is not here, which only makes the hit
// test visit more boxes.
bool MayIntersect(const PhysicalBoxFragment& fragment,
                  const HitTestResult& result,
                  const HitTestLocation& hit_test_location,
                  const PhysicalOffset& accumulated_offset);

// LayoutInline::NodeAtPoint(): the hit test of the fragments of an inline box
// that has a self-painting layer, where the fragment of the block that holds
// its lines is at `accumulated_offset`.
bool NodeAtPoint(const LayoutInline& inline_box,
                 HitTestResult& result,
                 const HitTestLocation& hit_test_location,
                 const PhysicalOffset& accumulated_offset,
                 HitTestPhase phase);

// BoxFragmentPainter's NodeAtPoint() and HitTestAllPhases(): the hit test of a
// box fragment and the boxes and lines in it that paint with it, in a phase or
// in all.
class BoxFragmentPainter {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit BoxFragmentPainter(const PhysicalBoxFragment& box);
  // The painter of the fragment of the box of `layer`, which the layer's hit
  // test makes. Blink's fragment knows its layer, which here lives only while
  // a hit test does.
  BoxFragmentPainter(const PhysicalBoxFragment& box, const PaintLayer& layer);
  // The painter of the fragment of an inline box, whose item is at
  // `inline_box_cursor`.
  BoxFragmentPainter(const InlineCursor& inline_box_cursor,
                     const FragmentItem& inline_box_item,
                     const PhysicalBoxFragment& fragment);

  // Returns whether the hit test is to stop, as a hit does unless the test
  // lists all that it hits.
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& physical_offset,
                   HitTestPhase phase);
  // The same in an inline formatting context, whose root is at
  // `inline_root_offset`.
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& physical_offset,
                   const PhysicalOffset& inline_root_offset,
                   HitTestPhase phase);
  bool HitTestAllPhases(HitTestResult& result,
                        const HitTestLocation& hit_test_location,
                        const PhysicalOffset& accumulated_offset);

 private:
  struct HitTestContext {
    CPPGC_STACK_ALLOCATED();

   public:
    // Add |node| to the results, and returns whether the hit test is to stop.
    bool AddNodeToResult(Node* node,
                         const PhysicalBoxFragment* box_fragment,
                         const PhysicalRect& bounds_rect,
                         const PhysicalOffset& offset) const;
    // Same as |AddNodeToResult|, except that |offset| is in the content
    // coordinate system rather than the container coordinate system. They
    // differ when |container| is a scroll container, which nothing is yet.
    bool AddNodeToResultWithContentOffset(Node* node,
                                          const PhysicalBoxFragment& container,
                                          const PhysicalRect& bounds_rect,
                                          PhysicalOffset offset) const;

    HitTestPhase phase;
    const HitTestLocation& location;
    // When traversing within an inline formatting context, this member
    // represents the offset of the root of the inline formatting context.
    PhysicalOffset inline_root_offset;
    // The result is set to this member, but its address does not change during
    // the traversal.
    HitTestResult* result;
  };

  bool NodeAtPoint(const HitTestContext& hit_test,
                   const PhysicalOffset& physical_offset);
  bool HitTestChildren(const HitTestContext& hit_test,
                       const PhysicalOffset& physical_offset);
  bool HitTestChildren(const HitTestContext& hit_test,
                       const PhysicalBoxFragment& container,
                       const InlineCursor& children,
                       const PhysicalOffset& physical_offset);
  bool HitTestItemsChildren(const HitTestContext& hit_test,
                            const PhysicalBoxFragment& container,
                            const InlineCursor& children);
  bool HitTestTextItem(const HitTestContext& hit_test,
                       const FragmentItem& text_item,
                       const InlineBackwardCursor& cursor);
  bool HitTestLineBoxFragment(const HitTestContext& hit_test,
                              const PhysicalLineBoxFragment& fragment,
                              const InlineBackwardCursor& cursor,
                              const PhysicalOffset& physical_offset);
  bool HitTestInlineChildBoxFragment(const HitTestContext& hit_test,
                                     const PhysicalBoxFragment& fragment,
                                     const InlineBackwardCursor& cursor,
                                     const PhysicalOffset& physical_offset);
  bool HitTestChildBoxItem(const HitTestContext& hit_test,
                           const PhysicalBoxFragment& container,
                           const FragmentItem& item,
                           const InlineBackwardCursor& cursor);
  bool ShouldHitTestCulledInlineAncestors(const HitTestContext& hit_test,
                                          const FragmentItem& item);
  bool HitTestFloatingChildItems(const HitTestContext& hit_test,
                                 const InlineCursor& children,
                                 const PhysicalOffset& accumulated_offset);
  bool HitTestBlockChildren(HitTestResult& result,
                            const HitTestLocation& hit_test_location,
                            PhysicalOffset accumulated_offset,
                            HitTestPhase phase);
  bool HitTestFloatingChildren(const HitTestContext& hit_test,
                               const PhysicalBoxFragment& container,
                               const PhysicalOffset& accumulated_offset);
  bool HitTestClippedOutByBorder(
      const HitTestLocation& hit_test_location,
      const PhysicalOffset& border_box_location) const;
  // The view hits the document element where no box of the document is.
  bool UpdateHitTestResultForView(const PhysicalRect& bounds_rect,
                                  const HitTestContext& hit_test) const;

  const PhysicalBoxFragment& box_fragment_;
  // The items of the lines of the fragment, or null if it holds no lines.
  const FragmentItems* items_;
  // The item of an inline box, and where it is.
  const FragmentItem* box_item_ = nullptr;
  const InlineCursor* inline_box_cursor_ = nullptr;
  // The layer of the box, when its hit test made the painter.
  const PaintLayer* layer_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BOX_FRAGMENT_PAINTER_H_
