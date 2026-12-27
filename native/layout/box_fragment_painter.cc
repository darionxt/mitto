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
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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

#include "mitto/layout/box_fragment_painter.h"

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/forms/layout_text_control.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/contoured_border_geometry.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_embedded_content.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/layout/pointer_events_hit_rules.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/text_geometry.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

namespace {

// LayoutObject::VisibleToHitTestRequest().
bool VisibleToHitTestRequest(const LayoutObject& object,
                             const HitTestRequest& request) {
  return object.Style().Visibility() == EVisibility::kVisible &&
         (request.IgnorePointerEventsNone() ||
          object.Style().UsedPointerEvents() != EPointerEvents::kNone);
}

// Layout hides the cells of a collapsed column, empty ones by `empty-cells`,
// and boxes that a line with an ellipsis has no room for. What is in such a
// cell can be hit all the same, as in Blink.
bool IsVisibleToPaint(const PhysicalFragment& fragment,
                      const ComputedStyle& style) {
  if (fragment.IsHiddenDueToLayout()) {
    return false;
  }
  if (style.Visibility() != EVisibility::kVisible) {
    auto display = style.Display();
    // Hidden section/row backgrounds still paint into cells.
    if (display != EDisplay::kTableRowGroup && display != EDisplay::kTableRow &&
        display != EDisplay::kTableColumn &&
        display != EDisplay::kTableColumnGroup) {
      return false;
    }
  }

  // When |LineTruncator| sets |IsHiddenDueToLayout|, it sets to the fragment in
  // the line. However, when it has self-painting layer, the fragment stored in
  // |LayoutBlockFlow| will be painted. Check |IsHiddenDueToLayout| of the
  // fragment in the inline formatting context.
  if (fragment.IsAtomicInline()) [[unlikely]] {
    const LayoutObject* const layout_object = fragment.GetLayoutObject();
    if (HasSelfPaintingLayer(*layout_object) &&
        layout_object->IsInInlineFormattingContext()) {
      InlineCursor cursor;
      cursor.MoveTo(*layout_object);
      if (cursor && cursor.Current().IsHiddenDueToLayout()) {
        return false;
      }
    }
  }
  return true;
}

bool IsVisibleToHitTest(const ComputedStyle& style,
                        const HitTestRequest& request) {
  return request.IgnorePointerEventsNone() ||
         style.UsedPointerEvents() != EPointerEvents::kNone;
}

bool IsVisibleToHitTest(const PhysicalFragment& fragment,
                        const HitTestRequest& request) {
  const ComputedStyle& style = fragment.Style();
  if (!IsVisibleToHitTest(style, request)) {
    return false;
  }
  if (IsVisibleToPaint(fragment, style)) {
    return true;
  }
  // Table parts that are not themselves visible can still contribute ink
  // to visible descendants.
  if (request.IsHitTestVisualOverflow() && fragment.IsTablePart())
      [[unlikely]] {
    return true;
  }
  return false;
}

// LayoutBox::IsInSelfHitTestingPhase() and its overrides, through
// PhysicalFragment::IsInSelfHitTestingPhase().
bool IsInSelfHitTestingPhase(const PhysicalFragment& fragment,
                             HitTestPhase phase) {
  if (fragment.IsFragmentainerBox()) {
    return false;
  }
  if (const auto* box = DynamicTo<LayoutBox>(fragment.GetLayoutObject())) {
    // Only hit-test the root <svg> container during the background
    // phase. (Hit-testing during the foreground phase would make us miss for
    // instance backgrounds of children inside <foreignObject>.)
    if (box->IsLayoutBlock() || box->IsSVGRoot()) {
      return phase == HitTestPhase::kSelfBlockBackground;
    }
    if (phase == HitTestPhase::kForeground) {
      return true;
    }
    return box->IsLayoutReplaced() && box->RespectsCSSOverflow() &&
           phase == HitTestPhase::kSelfBlockBackground;
  }
  if (fragment.IsInlineBox()) {
    return phase == HitTestPhase::kForeground;
  }
  // Assuming this is some sort of container, e.g. a fragmentainer (they don't
  // have a LayoutObject associated).
  return phase == HitTestPhase::kSelfBlockBackground;
}

// PhysicalBoxFragment::IsPaintedAtomically(): an atomic inline, a float, a
// flex item and a grid item paint all their phases as if they started a
// stacking context. Flex and grid layout here do not say so in the space
// they lay their items out in, which Blink's do.
bool IsPaintedAtomically(const PhysicalBoxFragment& fragment) {
  const auto* box = DynamicTo<LayoutBox>(fragment.GetLayoutObject());
  if (!box) {
    return false;
  }
  if (box->IsFlexItem() || box->IsGridItem()) {
    return true;
  }
  const LayoutResult* result = box->GetLayoutResult(0);
  return result && result->GetConstraintSpaceForCaching().IsPaintedAtomically();
}

// LayoutBox::ShouldClipOverflowAlongEitherAxis() and
// ShouldClipOverflowAlongBothAxis().
bool ShouldClipOverflowAlongEitherAxis(const LayoutBox& box) {
  return box.GetOverflowClipAxes() != kNoOverflowClip;
}

bool ShouldClipOverflowAlongBothAxis(const LayoutBox& box) {
  return box.GetOverflowClipAxes() == kOverflowClipBothAxis;
}

// LayoutBox::HasHitTestableOverflow(). Blink also asks whether anything
// overflows the box, which nothing here records the extent of: what may be
// outside of a box that does not clip it is anywhere.
bool HasHitTestableOverflow(const LayoutBox& box) {
  if (!ShouldClipOverflowAlongBothAxis(box)) {
    return true;
  }
  return box.ShouldApplyOverflowClipMargin() &&
         box.Style().OverflowClipMargin()->GetMargin() > 0;
}

bool HitTestAllPhasesInFragment(const PhysicalBoxFragment& fragment,
                                const HitTestLocation& hit_test_location,
                                PhysicalOffset accumulated_offset,
                                HitTestResult* result) {
  // Hit test all phases of inline blocks, inline tables, replaced elements and
  // non-positioned floats as if they created their own (pseudo- [1]) stacking
  // context. https://www.w3.org/TR/CSS22/zindex.html#painting-order
  //
  // [1] As if it creates a new stacking context, but any positioned descendants
  // and descendants which actually create a new stacking context should be
  // considered part of the parent stacking context, not this new one.
  if (!MayIntersect(fragment, *result, hit_test_location, accumulated_offset)) {
    return false;
  }

  return BoxFragmentPainter(fragment).HitTestAllPhases(
      *result, hit_test_location, accumulated_offset);
}

bool NodeAtPointInFragment(const PhysicalBoxFragment& fragment,
                           const HitTestLocation& hit_test_location,
                           PhysicalOffset accumulated_offset,
                           HitTestPhase phase,
                           HitTestResult* result) {
  if (!MayIntersect(fragment, *result, hit_test_location, accumulated_offset)) {
    return false;
  }

  return BoxFragmentPainter(fragment).NodeAtPoint(*result, hit_test_location,
                                                  accumulated_offset, phase);
}

// LayoutBox::CanResize(). An <iframe> may be resized too, which has no box
// here.
bool CanResize(const LayoutBox& box) {
  return box.IsScrollContainer() && box.Style().HasResize();
}

// The overflow controls of PaintLayerScrollableArea, in the border box of
// `box`, of `border_box_size`. Scrollbars here never overlay the content, nor
// are they custom.
class OverflowControls {
  CPPGC_STACK_ALLOCATED();

 public:
  OverflowControls(const LayoutBox& box, const gfx::Size& border_box_size)
      : box_(box),
        border_box_size_(border_box_size),
        has_horizontal_(box.GetScrollbars() &&
                        box.GetScrollbars()->HasHorizontal()),
        has_vertical_(box.GetScrollbars() &&
                      box.GetScrollbars()->HasVertical()),
        can_resize_(CanResize(box)) {}

  // PaintLayerScrollableArea::HasOverflowControls().
  bool HasOverflowControls() const {
    return has_horizontal_ || has_vertical_ || can_resize_;
  }

  // PaintLayerScrollableArea::HitTestOverflowControls().
  bool HitTest(const gfx::Point& local_point) const {
    if (!HasOverflowControls()) {
      return false;
    }

    if (can_resize_ && ResizerCornerRect().Contains(local_point)) {
      return true;
    }
    if (has_vertical_ && RectForVerticalScrollbar().Contains(local_point)) {
      return true;
    }
    if (has_horizontal_ && RectForHorizontalScrollbar().Contains(local_point)) {
      return true;
    }
    return false;
  }

 private:
  int VerticalThickness() const {
    return box_.GetScrollbars()->VerticalWidth(box_);
  }
  int HorizontalThickness() const {
    return box_.GetScrollbars()->HorizontalHeight(box_);
  }

  // CornerStart() in paint_layer_scrollable_area.cc.
  int CornerStart(int min_x, int max_x, int thickness) const {
    if (box_.Style().ShouldPlaceVerticalScrollbarOnLeft()) {
      return min_x + box_.Style().BorderLeftWidth();
    }
    return max_x - thickness - box_.Style().BorderRightWidth();
  }

  // PaintLayerScrollableArea::CornerRect(). Blink sizes the resizer of a box
  // without scrollbars as scrollbars of scrollbar-width auto, and here it is
  // as the box's own would be.
  gfx::Rect CornerRect() const {
    int horizontal_thickness;
    int vertical_thickness;
    if (!has_vertical_ && !has_horizontal_) {
      horizontal_thickness = Scrollbars::Thickness(box_);
      vertical_thickness = horizontal_thickness;
    } else if (has_vertical_ && !has_horizontal_) {
      horizontal_thickness = VerticalThickness();
      vertical_thickness = horizontal_thickness;
    } else if (has_horizontal_ && !has_vertical_) {
      vertical_thickness = HorizontalThickness();
      horizontal_thickness = vertical_thickness;
    } else {
      horizontal_thickness = VerticalThickness();
      vertical_thickness = HorizontalThickness();
    }
    return gfx::Rect(
        CornerStart(0, border_box_size_.width(), horizontal_thickness),
        border_box_size_.height() - vertical_thickness -
            box_.Style().BorderBottomWidth(),
        horizontal_thickness, vertical_thickness);
  }

  // PaintLayerScrollableArea::ScrollCornerRect().
  gfx::Rect ScrollCornerRect() const {
    // We have a scrollbar corner when a scrollbar is visible and not filling
    // the entire length of the box.
    // This happens when:
    // (a) A resizer is present and at least one scrollbar is present
    // (b) Both scrollbars are present.
    if ((has_horizontal_ && has_vertical_) ||
        (can_resize_ && (has_horizontal_ || has_vertical_))) {
      return CornerRect();
    }
    return gfx::Rect();
  }

  // PaintLayerScrollableArea::ResizerCornerRect() for a pointer.
  gfx::Rect ResizerCornerRect() const {
    if (!can_resize_) {
      return gfx::Rect();
    }
    return CornerRect();
  }

  gfx::Rect RectForVerticalScrollbar() const {
    const gfx::Rect scroll_corner = ScrollCornerRect();
    const PhysicalBoxStrut border = box_.BorderOutsets();

    const int left = box_.Style().ShouldPlaceVerticalScrollbarOnLeft()
                         ? border.left.ToInt()
                         : (border_box_size_.width() - border.right.ToInt() -
                            VerticalThickness());

    return gfx::Rect(left, border.top.ToInt(), VerticalThickness(),
                     border_box_size_.height() - border.VerticalSum().ToInt() -
                         scroll_corner.height());
  }

  gfx::Rect RectForHorizontalScrollbar() const {
    const gfx::Rect scroll_corner = ScrollCornerRect();
    const PhysicalBoxStrut border = box_.BorderOutsets();

    int left = border.left.ToInt();
    if (box_.Style().ShouldPlaceVerticalScrollbarOnLeft()) {
      left += has_vertical_ ? VerticalThickness() : ResizerCornerRect().width();
    }

    return gfx::Rect(left,
                     border_box_size_.height() - border.bottom.ToInt() -
                         HorizontalThickness(),
                     border_box_size_.width() - border.HorizontalSum().ToInt() -
                         scroll_corner.width(),
                     HorizontalThickness());
  }

  const LayoutBox& box_;
  const gfx::Size border_box_size_;
  const bool has_horizontal_;
  const bool has_vertical_;
  const bool can_resize_;
};

bool IsVisibleToPaint(const FragmentItem& item, const ComputedStyle& style) {
  return !item.IsHiddenDueToLayout() &&
         style.Visibility() == EVisibility::kVisible;
}

bool IsVisibleToHitTest(const FragmentItem& item,
                        const HitTestRequest& request) {
  const ComputedStyle& style = item.Style();
  if (!item.IsSvgText()) {
    return IsVisibleToPaint(item, style) && IsVisibleToHitTest(style, request);
  }

  if (item.IsHiddenDueToLayout()) {
    return false;
  }
  const PointerEventsHitRules hit_rules = PointerEventsHitRulesFor(
      SvgHitTesting::kText, request, style.UsedPointerEvents());
  if (hit_rules.require_visible &&
      style.Visibility() != EVisibility::kVisible) {
    return false;
  }
  if (hit_rules.can_hit_bounding_box ||
      (hit_rules.can_hit_stroke &&
       (svg_layout_support::HasStroke(style) || !hit_rules.require_stroke)) ||
      (hit_rules.can_hit_fill &&
       (svg_layout_support::HasFill(style) || !hit_rules.require_fill))) {
    return IsVisibleToHitTest(style, request);
  }
  return false;
}

// Whether the fragment is of a <text>, as PhysicalFragment::IsSvgText() says.
bool IsSvgText(const PhysicalBoxFragment& fragment) {
  const LayoutObject* const layout_object = fragment.GetLayoutObject();
  return fragment.IsCSSBox() && layout_object && layout_object->IsSVGText();
}

// FragmentItem::HasSelfPaintingLayer() and that of PhysicalFragment.
bool HasSelfPaintingLayer(const FragmentItem& item) {
  const PhysicalBoxFragment* const box_fragment = item.BoxFragment();
  return box_fragment && box_fragment->IsCSSBox() &&
         HasSelfPaintingLayer(*box_fragment->GetLayoutObject());
}

// The HTML element that the box is of, or null if it is of something else.
const HTMLElement* HtmlElementOf(const LayoutBox& box) {
  const Node* const node = box.GetNode();
  return node && node->IsElementNode() &&
                 static_cast<const Element*>(node)->IsHTMLElement()
             ? static_cast<const HTMLElement*>(node)
             : nullptr;
}

// Whether a replaced box is of an image or of the root of an SVG image, rather
// than of a media element, a canvas, a frame or a plugin, which is not told
// apart from an image here.
bool IsImageOrSvgRoot(const LayoutBox& box) {
  const HTMLElement* const element = HtmlElementOf(box);
  return !element || std::ranges::none_of(
                         std::to_array<std::u16string_view>(
                             {u"audio", u"canvas", u"embed", u"fencedframe",
                              u"frame", u"iframe", u"object", u"video"}),
                         [element](std::u16string_view name) {
                           return element->LocalName() == name;
                         });
}

// CanPaintMultipleFragments(): the fragments of an inline box are its parts on
// each line. A box that never breaks has several only in a table's header or
// footer that is repeated, and only some kinds of them are painted again.
bool CanPaintMultipleFragments(const PhysicalBoxFragment& fragment) {
  if (!fragment.IsCSSBox()) {
    return true;
  }
  DCHECK(fragment.GetLayoutObject());
  const auto* const box = DynamicTo<LayoutBox>(fragment.GetLayoutObject());
  if (!box || !box->IsMonolithic()) {
    return true;
  }
  if (box->IsScrollContainer()) {
    return false;
  }
  if (box->IsLayoutReplaced()) {
    return IsImageOrSvgRoot(*box);
  }
  const HTMLElement* const element = HtmlElementOf(*box);
  return !element || !element->IsFormControlElement();
}

// Whether a line box of `container`, whose layer is `layer` when the layer's
// hit test made the painter, gives its hit in the background phase, beneath
// the children of a negative z-index, rather than in the foreground one.
bool ShouldDeferLineBoxHitToBackground(const PhysicalBoxFragment& container,
                                       const PaintLayer* layer,
                                       const PhysicalFragment& line_box,
                                       const HitTestRequest& request) {
  DCHECK(line_box.IsLineBox());
  if (!layer || !IsStackingContext(layer->GetLayoutObject()) ||
      request.IsHitTestVisualOverflow() ||
      // A line box that paints is above negative z-index children.
      // LineBoxFragmentPainter::NeedsPaint().
      line_box.UsesFirstLineStyle() ||
      !IsInSelfHitTestingPhase(container, HitTestPhase::kSelfBlockBackground)) {
    return false;
  }
  return !layer->NegZOrderList().empty();
}

// LayoutInline::HitTestCulledInline(): the hit test of an inline box that has
// no box fragments of its own, by the rects of what is in it on each line,
// within the lines that `parent_cursor` walks. `accumulated_offset` is the
// offset of the fragment that holds the lines.
bool HitTestCulledInline(const LayoutInline& inline_box,
                         HitTestResult& result,
                         const HitTestLocation& hit_test_location,
                         const PhysicalOffset& accumulated_offset,
                         const InlineCursor& parent_cursor) {
  if (!VisibleToHitTestRequest(inline_box, result.GetHitTestRequest())) {
    return false;
  }

  HitTestLocation adjusted_location(hit_test_location, -accumulated_offset);
  std::vector<gfx::Rect> region_result;
  bool intersected = false;

  // NG generates purely physical rectangles here.

  // Iterate fragments for |this|, including culled inline, but only that are
  // descendants of |parent_cursor|.
  DCHECK(inline_box.IsDescendantOf(parent_cursor.GetLayoutBlockFlow()));
  InlineCursor cursor(parent_cursor);
  cursor.MoveToIncludingCulledInline(inline_box);
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    // Block-in-inline is inline in the box tree, and may appear as a child of
    // a culled inline, but it should be painted and hit-tested as block
    // painting-order-wise. Don't include it as part of the culled inline
    // region. https://www.w3.org/TR/CSS22/zindex.html#painting-order
    if (const auto* fragment = cursor.Current().BoxFragment()) {
      if (fragment->IsOpaque()) [[unlikely]] {
        continue;
      }
    }
    const PhysicalRect rect = cursor.Current().RectInContainerFragment();
    if (adjusted_location.Intersects(rect)) {
      intersected = true;
      region_result.push_back(ToEnclosingRect(rect));
    }
  }

  if (intersected) {
    UpdateHitTestResult(inline_box, result, adjusted_location.Point());
    if (result.AddNodeToListBasedTestResult(inline_box.GetNode(),
                                            adjusted_location,
                                            region_result) == kStopHitTesting) {
      return true;
    }
  }
  return false;
}

// Whether `location` hits the rect of one of `items`, which are those of a
// line. Where it hits none, it hits no culled inline box of the line, each of
// which would look through all of them. Blink has asked the line's ink overflow
// by then, which is not worked out for this.
bool HitsAnyItem(const InlineCursor& items, const HitTestLocation& location) {
  for (InlineCursor cursor(items); cursor; cursor.MoveToNext()) {
    if (location.Intersects(cursor.Current().RectInContainerFragment())) {
      return true;
    }
  }
  return false;
}

// Hit tests inline ancestor elements of |fragment| who do not have their own
// box fragments.
// @param physical_offset Physical offset of |fragment| in the paint layer.
bool HitTestCulledInlineAncestors(
    HitTestResult& result,
    const InlineCursor& parent_cursor,
    const LayoutObject* current,
    const LayoutObject* limit,
    const InlineCursorPosition& previous_sibling,
    const HitTestLocation& hit_test_location,
    const PhysicalOffset fallback_accumulated_offset) {
  DCHECK(current != limit && current->IsDescendantOf(limit));

  // Check ancestors only when |current| is the first fragment in this line.
  if (previous_sibling && current == previous_sibling.GetLayoutObject()) {
    return false;
  }

  for (const LayoutObject* parent = current->Parent();
       parent && parent != limit; current = parent, parent = parent->Parent()) {
    // |culled_parent| is a culled inline element to be hit tested, since it's
    // "between" |fragment| and |fragment->Parent()| but doesn't have its own
    // box fragment.
    // To ensure the correct hit test ordering, |culled_parent| must be hit
    // tested only once after all of its descendants are hit tested:
    // - Shortcut: when |current_layout_object| is the only child (of
    // |culled_parent|), since it's just hit tested, we can safely hit test its
    // parent;
    // - General case: we hit test |culled_parent| only when it is not an
    // ancestor of |previous_sibling|; otherwise, |previous_sibling| has to be
    // hit tested first.
    // TODO(crbug.com/849331): It's wrong for bidi inline fragmentation. Fix it.
    const bool has_sibling =
        current->PreviousSibling() || current->NextSibling();
    if (has_sibling && previous_sibling &&
        !previous_sibling.Item()->IsFloating() &&
        previous_sibling.GetLayoutObject()->IsDescendantOf(parent)) {
      break;
    }

    if (const auto* parent_layout_inline = DynamicTo<LayoutInline>(parent)) {
      if (HitTestCulledInline(*parent_layout_inline, result, hit_test_location,
                              fallback_accumulated_offset, parent_cursor)) {
        return true;
      }
    }
  }

  return false;
}

bool HitTestCulledInlineAncestors(HitTestResult& result,
                                  const PhysicalBoxFragment& container,
                                  const InlineCursor& parent_cursor,
                                  const FragmentItem& item,
                                  const InlineCursorPosition& previous_sibling,
                                  const HitTestLocation& hit_test_location,
                                  const PhysicalOffset& physical_offset) {
  // Ellipsis can appear under a different parent from the ellipsized object
  // that it can confuse culled inline logic.
  if (item.IsEllipsis()) [[unlikely]] {
    return false;
  }
  // To be passed as |accumulated_offset| to LayoutInline::HitTestCulledInline,
  // where it equals the physical offset of the containing block in paint layer.
  const PhysicalOffset fallback_accumulated_offset =
      physical_offset - item.OffsetInContainerFragment();
  return HitTestCulledInlineAncestors(
      result, parent_cursor, item.GetLayoutObject(),
      // Limit the traversal up to the container fragment, or its container if
      // the fragment is not a CSSBox.
      container.GetSelfOrContainerLayoutObject(), previous_sibling,
      hit_test_location, fallback_accumulated_offset);
}

}  // namespace

bool MayIntersect(const PhysicalBoxFragment& fragment,
                  const HitTestResult& result,
                  const HitTestLocation& hit_test_location,
                  const PhysicalOffset& accumulated_offset) {
  const auto* box = DynamicTo<LayoutBox>(fragment.GetLayoutObject());
  if (!box) {
    return true;
  }
  // The root scroller always fills the whole view.
  if (box->IsLayoutView()) [[unlikely]] {
    return true;
  }
  const HitTestRequest& request = result.GetHitTestRequest();
  PhysicalRect overflow_box(PhysicalOffset(), box->StitchedSize());
  if (request.IsHitTestVisualOverflow()) [[unlikely]] {
    overflow_box =
        request.GetInkOverflow().VisualOverflowRectIncludingFilters(*box);
  } else if (HasHitTestableOverflow(*box)) {
    if (!ShouldClipOverflowAlongEitherAxis(*box)) {
      return true;
    }
    overflow_box.Unite(OverflowClipRect(*box));
  }
  overflow_box.Move(accumulated_offset);
  return hit_test_location.Intersects(overflow_box);
}

Node* NodeForHitTest(const LayoutObject& object) {
  // If we are in the margins of block elements that are part of a
  // block-in-inline we're actually still inside the enclosing element
  // that was split. Use the appropriate inner node.
  if (object.IsBlockInInline()) [[unlikely]] {
    DCHECK(object.Parent());
    DCHECK(object.Parent()->IsLayoutInline());
    return NodeForHitTest(*object.Parent());
  }

  if (Node* node = object.GetNode()) {
    return node;
  }

  const LayoutObject* parent = object.Parent();
  if (!parent) {
    return nullptr;
  }

  // If we hit the anonymous layout-objects within generated content we should
  // actually hit the generated content so walk up to the PseudoElement.
  const bool use_parent_node = ([&]() {
    switch (parent->Style().StyleType()) {
      case kPseudoIdAfter:
      case kPseudoIdBefore:
      case kPseudoIdFirstLetter:
      case kPseudoIdInterestButton:
      case kPseudoIdMarker:
      case kPseudoIdScrollButton:
      case kPseudoIdScrollButtonBlockStart:
      case kPseudoIdScrollButtonInlineStart:
      case kPseudoIdScrollButtonInlineEnd:
      case kPseudoIdScrollButtonBlockEnd:
      case kPseudoIdScrollMarker:
        return true;
      default:
        return false;
    }
  })();

  if (use_parent_node) {
    for (; parent; parent = parent->Parent()) {
      if (Node* node = parent->GetNode()) {
        return node;
      }
    }
  }

  return nullptr;
}

Node* NodeForHitTest(const PhysicalFragment& fragment) {
  if (fragment.IsFragmentainerBox()) {
    return nullptr;
  }
  // That of a line is the block that it is in.
  return NodeForHitTest(*fragment.GetSelfOrContainerLayoutObject());
}

void UpdateHitTestResult(const LayoutObject& object,
                         HitTestResult& result,
                         const PhysicalOffset& point) {
  if (result.InnerNode()) {
    return;
  }

  // LayoutInline::UpdateHitTestResult().
  if (object.IsLayoutInline()) {
    if (Node* n = object.GetNode()) {
      result.SetNodeAndPosition(n, point);
    }
    return;
  }

  if (!object.IsLayoutView()) {
    if (Node* node = NodeForHitTest(object)) {
      result.SetNodeAndPosition(node, point);
    }
    return;
  }

  // LayoutView::UpdateHitTestResult().
  Node* const node = object.GetDocument().DocumentElement();
  if (!node) {
    return;
  }
  PhysicalOffset adjusted_point = point;
  if (const auto* layout_box = DynamicTo<LayoutBox>(node->GetLayoutObject())) {
    adjusted_point -= layout_box->PhysicalLocation();
  }
  if (object.IsScrollContainer()) {
    adjusted_point += ScrolledContentOffset(To<LayoutBox>(object));
  }
  result.SetNodeAndPosition(node, adjusted_point);
}

bool HitTestOverflowControl(const LayoutBox& box,
                            HitTestResult& result,
                            const HitTestLocation& hit_test_location,
                            const PhysicalOffset& adjusted_location) {
  // PaintLayerScrollableArea::PixelSnappedBorderBoxSize(), with the offset of
  // the box in the layer whose space the location is in as its paint offset.
  const OverflowControls controls(
      box,
      PhysicalRect(adjusted_location, box.StitchedSize()).PixelSnappedSize());
  if (!controls.HasOverflowControls()) {
    return false;
  }

  if (!VisibleToHitTestRequest(box, result.GetHitTestRequest())) {
    return false;
  }

  const PhysicalOffset local_point =
      hit_test_location.Point() - adjusted_location;
  if (!controls.HitTest(ToRoundedPoint(local_point))) {
    return false;
  }

  UpdateHitTestResult(box, result, local_point);
  return result.AddNodeToListBasedTestResult(
             NodeForHitTest(box), hit_test_location) == kStopHitTesting;
}

bool NodeAtPoint(const LayoutInline& inline_box,
                 size_t container_fragment_index,
                 HitTestResult& result,
                 const HitTestLocation& hit_test_location,
                 const PhysicalOffset& accumulated_offset,
                 HitTestPhase phase) {
  // In LayoutNG, we reach here only when called from
  // PaintLayer::HitTestContents() without going through any ancestor, in
  // which case the element must have self painting layer.
  DCHECK(HasSelfPaintingLayer(inline_box));
  InlineCursor cursor;
  cursor.MoveTo(inline_box);
  if (!cursor) {
    return false;
  }
  // No inline box is in the children of a canvas that draws them.
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    // Block fragmentation requires us to know which fragmentainer to hit test,
    // as each fragment of the block has an offset of its own.
    if (cursor.ContainerFragmentIndex() != container_fragment_index) {
      continue;
    }
    DCHECK(cursor.Current().Item());
    const FragmentItem& item = *cursor.Current().Item();
    const PhysicalBoxFragment* box_fragment = item.BoxFragment();
    DCHECK(box_fragment);
    // BoxFragmentPainter::NodeAtPoint() takes an offset that is accumulated
    // up to the fragment itself. Compute this offset.
    const PhysicalOffset child_offset =
        accumulated_offset + item.OffsetInContainerFragment();
    if (BoxFragmentPainter(cursor, item, *box_fragment)
            .NodeAtPoint(result, hit_test_location, child_offset,
                         accumulated_offset, phase)) {
      return true;
    }
  }
  return false;
}

BoxFragmentPainter::BoxFragmentPainter(const PhysicalBoxFragment& box)
    : box_fragment_(box), items_(box.Items()) {}

BoxFragmentPainter::BoxFragmentPainter(const PhysicalBoxFragment& box,
                                       const PaintLayer& layer)
    : BoxFragmentPainter(box) {
  layer_ = &layer;
}

BoxFragmentPainter::BoxFragmentPainter(const InlineCursor& inline_box_cursor,
                                       const FragmentItem& inline_box_item,
                                       const PhysicalBoxFragment& fragment)
    : box_fragment_(fragment),
      items_(fragment.Items()),
      box_item_(&inline_box_item),
      inline_box_cursor_(&inline_box_cursor) {
  DCHECK_EQ(inline_box_item.BoxFragment(), &fragment);
  DCHECK_EQ(inline_box_cursor.Current().Item(), &inline_box_item);
}

bool BoxFragmentPainter::HitTestContext::AddNodeToResult(
    Node* node,
    const PhysicalBoxFragment* box_fragment,
    const PhysicalRect& bounds_rect,
    const PhysicalOffset& offset) const {
  if (node && !result->InnerNode()) {
    result->SetNodeAndPosition(node, box_fragment, location.Point() - offset);
  }
  return result->AddNodeToListBasedTestResult(node, location, bounds_rect) ==
         kStopHitTesting;
}

bool BoxFragmentPainter::HitTestContext::AddNodeToResultWithContentOffset(
    Node* node,
    const PhysicalBoxFragment& container,
    const PhysicalRect& bounds_rect,
    PhysicalOffset offset) const {
  if (container.IsScrollContainer()) {
    offset +=
        ScrolledContentOffset(To<LayoutBox>(*container.GetLayoutObject()));
  }
  return AddNodeToResult(node, &container, bounds_rect, offset);
}

bool BoxFragmentPainter::HitTestContext::AddNodeToResultWithContentOffset(
    Node* node,
    const PhysicalBoxFragment& container,
    const gfx::QuadF& quad,
    PhysicalOffset offset) const {
  if (container.IsScrollContainer()) {
    offset +=
        ScrolledContentOffset(To<LayoutBox>(*container.GetLayoutObject()));
  }
  if (node && !result->InnerNode()) {
    result->SetNodeAndPosition(node, &container, location.Point() - offset);
  }
  return result->AddNodeToListBasedTestResult(node, location, quad) ==
         kStopHitTesting;
}

bool BoxFragmentPainter::NodeAtPoint(HitTestResult& result,
                                     const HitTestLocation& hit_test_location,
                                     const PhysicalOffset& physical_offset,
                                     HitTestPhase phase) {
  HitTestContext hit_test{phase, hit_test_location, physical_offset, &result};
  return NodeAtPoint(hit_test, physical_offset);
}

bool BoxFragmentPainter::NodeAtPoint(HitTestResult& result,
                                     const HitTestLocation& hit_test_location,
                                     const PhysicalOffset& physical_offset,
                                     const PhysicalOffset& inline_root_offset,
                                     HitTestPhase phase) {
  HitTestContext hit_test{phase, hit_test_location, inline_root_offset,
                          &result};
  return NodeAtPoint(hit_test, physical_offset);
}

bool BoxFragmentPainter::NodeAtPoint(const HitTestContext& hit_test,
                                     const PhysicalOffset& physical_offset) {
  const bool stop_hit_testing = HitTestFragment(hit_test, physical_offset);
  // The text controls have a NodeAtPoint() of their own in Blink.
  const LayoutObject* const layout_object = box_fragment_.GetLayoutObject();
  if (layout_object && layout_object->IsTextControl()) {
    HandHitToInnerEditor(To<LayoutBox>(*layout_object), hit_test.location,
                         physical_offset, *hit_test.result);
  }
  return stop_hit_testing;
}

bool BoxFragmentPainter::HitTestFragment(
    const HitTestContext& hit_test,
    const PhysicalOffset& physical_offset) {
  const PhysicalBoxFragment& fragment = box_fragment_;
  // Creating a BoxFragmentPainter is a significant cost, especially in broad
  // trees. Should check before getting here, whether the fragment might
  // intersect or not.
  DCHECK(MayIntersect(fragment, *hit_test.result, hit_test.location,
                      physical_offset));

  if (!fragment.IsFirstForNode() && !CanPaintMultipleFragments(fragment)) {
    return false;
  }

  const LayoutObject* layout_object = fragment.GetLayoutObject();
  const auto* layout_box = DynamicTo<LayoutBox>(layout_object);
  const bool has_self_painting_layer = fragment.IsCSSBox() && layout_object &&
                                       HasSelfPaintingLayer(*layout_object);
  if (hit_test.phase == HitTestPhase::kForeground && !has_self_painting_layer &&
      layout_box &&
      HitTestOverflowControl(*layout_box, *hit_test.result, hit_test.location,
                             physical_offset)) {
    return true;
  }

  if (HitTestChildFrame(hit_test, physical_offset)) {
    return true;
  }

  const PhysicalSize& size = fragment.Size();
  const ComputedStyle& style = fragment.Style();
  // What content-visibility hides has no boxes here, so no display lock
  // keeps the hit test out of a box's children.
  bool skip_children =
      layout_object &&
      layout_object == hit_test.result->GetHitTestRequest().GetStopNode();
  if (!skip_children && fragment.IsCSSBox() && layout_box &&
      ShouldClipOverflowAlongEitherAxis(*layout_box)) {
    // PaintLayer::HitTestFragmentsWithPhase() checked the fragments'
    // foreground rect for intersection if a layer is self painting,
    // so only do the overflow clip check here for non-self-painting layers.
    if (!has_self_painting_layer) {
      PhysicalRect clip_rect = OverflowClipRect(*layout_box);
      clip_rect.Move(physical_offset);
      if (!hit_test.location.Intersects(clip_rect)) {
        skip_children = true;
      }
    }
    // Also check border-radius clipping. A border-shape would clip as its
    // shape does, which nothing here has.
    if (!skip_children && HasBorderRadius(style)) {
      PhysicalRect bounds_rect(physical_offset, size);
      skip_children = !hit_test.location.Intersects(
          PixelSnappedContouredInnerBorder(style, bounds_rect));
    }
  }

  if (!skip_children) {
    if (!box_fragment_.IsScrollContainer()) {
      if (HitTestChildren(hit_test, physical_offset)) {
        return true;
      }
    } else {
      const PhysicalOffset scrolled_offset =
          physical_offset - PixelSnappedScrollOffset();
      const HitTestContext adjusted_hit_test{hit_test.phase, hit_test.location,
                                             scrolled_offset, hit_test.result};
      if (HitTestChildren(adjusted_hit_test, scrolled_offset)) {
        return true;
      }
    }
  }

  if (!hit_test.result->GetHitTestRequest().IsHitTestVisualOverflow()) {
    // Check if the location is outside any border-radius.
    if (HasBorderRadius(style)) {
      if (HitTestClippedOutByBorder(hit_test.location, physical_offset)) {
        return false;
      }
    }
  }

  bool pointer_events_bounding_box = false;
  bool hit_test_self = IsInSelfHitTestingPhase(fragment, hit_test.phase);
  if (hit_test_self) {
    // Table row and table section are never a hit target for regular hit test,
    // but they are targets when testing for occlusion.
    // SVG <text> is not a hit target except if 'pointer-events: bounding-box'.
    if (fragment.IsTableRow() || fragment.IsTableSection()) {
      hit_test_self =
          hit_test.result->GetHitTestRequest().IsHitTestVisualOverflow();
    } else if (IsSvgText(fragment)) {
      pointer_events_bounding_box =
          style.UsedPointerEvents() == EPointerEvents::kBoundingBox;
      hit_test_self =
          pointer_events_bounding_box ||
          hit_test.result->GetHitTestRequest().IsHitTestVisualOverflow();
    }
  }

  // Now hit test ourselves.
  if (hit_test_self) {
    if (!IsVisibleToHitTest(fragment, hit_test.result->GetHitTestRequest()))
        [[unlikely]] {
      return false;
    }
    if (fragment.IsOpaque()) [[unlikely]] {
      return false;
    }
  } else if (fragment.IsOpaque() && hit_test.result->HasListBasedResult() &&
             IsVisibleToHitTest(fragment, hit_test.result->GetHitTestRequest()))
      [[unlikely]] {
    // Opaque fragments should not hit, but they are still ancestors in the DOM
    // tree. They should be added to the list-based result as ancestors if
    // descendants hit.
    hit_test_self = true;
  }
  if (hit_test_self) {
    PhysicalRect bounds_rect(physical_offset, size);
    if (hit_test.result->GetHitTestRequest().IsHitTestVisualOverflow())
        [[unlikely]] {
      bounds_rect = InkOverflowIncludingFilters(
          hit_test.result->GetHitTestRequest().GetInkOverflow());
      bounds_rect.Move(physical_offset);
    } else if (pointer_events_bounding_box) [[unlikely]] {
      bounds_rect =
          PhysicalRect::EnclosingRect(layout_object->ObjectBoundingBox());
    }
    // TODO(kojii): Don't have good explanation why only inline box needs to
    // snap, but matches to legacy and fixes crbug.com/976606.
    if (fragment.IsInlineBox()) {
      bounds_rect = PhysicalRect(ToPixelSnappedRect(bounds_rect));
    }
    if (hit_test.location.Intersects(bounds_rect)) {
      DCHECK(!box_item_ || box_item_->BoxFragment() == &fragment);
      if (box_item_ && box_item_->IsInlineBox()) {
        DCHECK(inline_box_cursor_);
        if (hit_test.AddNodeToResultWithContentOffset(
                NodeForHitTest(fragment),
                inline_box_cursor_->ContainerFragment(), bounds_rect,
                physical_offset - box_item_->OffsetInContainerFragment())) {
          return true;
        }
      } else {
        if (UpdateHitTestResultForView(bounds_rect, hit_test)) {
          return true;
        }
        if (hit_test.AddNodeToResult(NodeForHitTest(fragment), &box_fragment_,
                                     bounds_rect, physical_offset)) {
          return true;
        }
      }
    }
  }

  return false;
}

PhysicalRect BoxFragmentPainter::InkOverflowIncludingFilters(
    InkOverflow& ink_overflow) const {
  const auto& box = To<LayoutBoxModelObject>(*box_fragment_.GetLayoutObject());
  if (box_item_) {
    return ink_overflow.ApplyFiltersToRect(
        box, ink_overflow.SelfInkOverflowRect(*inline_box_cursor_));
  }
  DCHECK(!box_fragment_.IsInlineBox());
  return ink_overflow.VisualOverflowRectIncludingFilters(box);
}

bool BoxFragmentPainter::HitTestChildFrame(
    const HitTestContext& hit_test,
    const PhysicalOffset& physical_offset) const {
  const HitTestRequest& request = hit_test.result->GetHitTestRequest();
  const auto* const frame_box =
      DynamicTo<LayoutEmbeddedContent>(box_fragment_.GetLayoutObject());
  if (!frame_box || hit_test.phase != HitTestPhase::kForeground ||
      !request.AllowsChildFrameContent() || !request.GetStopNode() ||
      !VisibleToHitTestRequest(*frame_box, request)) {
    return false;
  }
  const LayoutView* child_view = request.GetStopNode()->View();
  while (child_view) {
    const LayoutBox* const owner = OwnerLayoutBox(*child_view);
    if (owner == frame_box) {
      break;
    }
    child_view = owner ? owner->View() : nullptr;
  }
  if (!child_view) {
    return false;
  }

  PhysicalOffset offset =
      physical_offset + PhysicalContentBoxRect(*frame_box).offset;
  // To hit test where we paint, adjust the offset by the paint offset subpixels
  // to be consistent with PrePaint and Paint when we round paint offset when
  // crossing frame boundaries.
  const PhysicalOffset frame_paint_offset =
      request.GetPaintProperties().LocalBorderBox(*frame_box).paint_offset +
      PhysicalContentBoxRect(*frame_box).offset;
  offset -=
      frame_paint_offset - PhysicalOffset(ToRoundedPoint(frame_paint_offset));

  const HitTestLocation child_location(hit_test.location, -offset);
  HitTestResult child_result(
      HitTestRequest(request.GetType() | HitTestRequest::kChildFrameHitTest,
                     request.GetStopNode(), request.GetInkOverflow(),
                     request.GetPaintProperties()),
      child_location);
  if (!HitTestView(*child_view, child_location, child_result)) {
    return false;
  }
  *hit_test.result = child_result;
  return true;
}

bool BoxFragmentPainter::UpdateHitTestResultForView(
    const PhysicalRect& bounds_rect,
    const HitTestContext& hit_test) const {
  const LayoutObject* layout_object = box_fragment_.GetLayoutObject();
  if (!layout_object || !layout_object->IsLayoutView() ||
      hit_test.result->InnerNode()) {
    return false;
  }
  auto* element = layout_object->GetDocument().DocumentElement();
  if (!element) {
    return false;
  }
  const auto children = box_fragment_.Children();
  auto it =
      std::ranges::find_if(children, [&](const PhysicalFragmentLink& child) {
        return child->GetNode() == element;
      });
  if (it == children.end()) {
    return false;
  }
  return hit_test.AddNodeToResultWithContentOffset(
      element, To<PhysicalBoxFragment>(*it->get()), bounds_rect, it->Offset());
}

bool BoxFragmentPainter::HitTestAllPhases(
    HitTestResult& result,
    const HitTestLocation& hit_test_location,
    const PhysicalOffset& accumulated_offset) {
  // Logic taken from LayoutObject::HitTestAllPhases().
  if (NodeAtPoint(result, hit_test_location, accumulated_offset,
                  HitTestPhase::kForeground)) {
    return true;
  }
  if (NodeAtPoint(result, hit_test_location, accumulated_offset,
                  HitTestPhase::kFloat)) {
    return true;
  }
  if (NodeAtPoint(result, hit_test_location, accumulated_offset,
                  HitTestPhase::kDescendantBlockBackgrounds)) {
    return true;
  }
  if (NodeAtPoint(result, hit_test_location, accumulated_offset,
                  HitTestPhase::kSelfBlockBackground)) {
    return true;
  }
  return false;
}

bool BoxFragmentPainter::HitTestChildren(
    const HitTestContext& hit_test,
    const PhysicalOffset& accumulated_offset) {
  if (const auto* const svg_root =
          DynamicTo<LayoutSVGRoot>(box_fragment_.GetLayoutObject())) {
    return svg_root->HitTestChildren(*hit_test.result, hit_test.location,
                                     accumulated_offset, hit_test.phase);
  }
  if (inline_box_cursor_) [[unlikely]] {
    InlineCursor descendants = inline_box_cursor_->CursorForDescendants();
    if (descendants) {
      return HitTestChildren(hit_test, box_fragment_, descendants,
                             accumulated_offset);
    }
    return false;
  }
  if (items_) {
    InlineCursor cursor(box_fragment_, *items_);
    return HitTestChildren(hit_test, box_fragment_, cursor, accumulated_offset);
  }
  // Check descendants of this fragment because floats may be in the
  // |FragmentItems| of the descendants. No fragment says whether it has floats
  // in it here, which Blink asks first, to save the walk.
  if (hit_test.phase == HitTestPhase::kFloat) {
    return HitTestFloatingChildren(hit_test, box_fragment_, accumulated_offset);
  }
  return HitTestBlockChildren(*hit_test.result, hit_test.location,
                              accumulated_offset, hit_test.phase);
}

bool BoxFragmentPainter::HitTestChildren(
    const HitTestContext& hit_test,
    const PhysicalBoxFragment& container,
    const InlineCursor& children,
    const PhysicalOffset& accumulated_offset) {
  if (children.HasRoot()) {
    return HitTestItemsChildren(hit_test, container, children);
  }
  // Hits nothing if there were no children.
  return false;
}

bool BoxFragmentPainter::HitTestTextItem(const HitTestContext& hit_test,
                                         const FragmentItem& text_item,
                                         const InlineBackwardCursor& cursor) {
  DCHECK(text_item.IsText());

  if (hit_test.phase != HitTestPhase::kForeground) {
    return false;
  }
  if (!IsVisibleToHitTest(text_item, hit_test.result->GetHitTestRequest())) {
    return false;
  }

  if (text_item.HasSvgTransformForBoundingBox()) {
    const gfx::QuadF quad = text_item.SvgUnscaledQuad();
    if (!hit_test.location.Intersects(quad)) {
      return false;
    }
    return hit_test.AddNodeToResultWithContentOffset(
        NodeForHitTest(*text_item.GetLayoutObject()),
        cursor.ContainerFragment(), quad, hit_test.inline_root_offset);
  }

  // No text is combined upright.
  // TODO(layout-dev): Clip to line-top/bottom.
  PhysicalRect rect =
      ComputeTextBoundsRectForHitTest(text_item, hit_test.inline_root_offset);
  if (const HitTestRequest& request = hit_test.result->GetHitTestRequest();
      request.IsHitTestVisualOverflow()) [[unlikely]] {
    rect = request.GetInkOverflow().InkOverflowRect(InlineCursor(cursor));
    rect.Move(hit_test.inline_root_offset +
              text_item.OffsetInContainerFragment());
  }
  if (!hit_test.location.Intersects(rect)) {
    return false;
  }

  return hit_test.AddNodeToResultWithContentOffset(
      NodeForHitTest(*text_item.GetLayoutObject()), cursor.ContainerFragment(),
      rect, hit_test.inline_root_offset);
}

bool BoxFragmentPainter::HitTestLineBoxFragment(
    const HitTestContext& hit_test,
    const PhysicalLineBoxFragment& fragment,
    const InlineBackwardCursor& cursor,
    const PhysicalOffset& physical_offset) {
  DCHECK_EQ(cursor.Current()->LineBoxFragment(), &fragment);
  // Blink first asks whether the line's ink overflow, where all that is in it
  // is, has the location, to save the walk. Other hit tests do without it, as
  // it is not worked out for them.
  if (const HitTestRequest& request = hit_test.result->GetHitTestRequest();
      request.IsHitTestVisualOverflow()) [[unlikely]] {
    PhysicalRect overflow_rect =
        request.GetInkOverflow().InkOverflowRect(InlineCursor(cursor));
    overflow_rect.Move(physical_offset);
    if (!hit_test.location.Intersects(overflow_rect)) {
      return false;
    }
  }

  if (HitTestChildren(hit_test, box_fragment_, cursor.CursorForDescendants(),
                      physical_offset)) {
    return true;
  }

  if (hit_test.phase != HitTestPhase::kForeground &&
      hit_test.phase != HitTestPhase::kSelfBlockBackground) {
    return false;
  }

  const bool defer_to_background = ShouldDeferLineBoxHitToBackground(
      box_fragment_, layer_, fragment, hit_test.result->GetHitTestRequest());
  if (defer_to_background) {
    if (hit_test.phase == HitTestPhase::kForeground) {
      return false;
    }
    const auto* layout_box =
        DynamicTo<LayoutBox>(box_fragment_.GetLayoutObject());
    if (layout_box && ShouldClipOverflowAlongEitherAxis(*layout_box)) {
      // PaintLayer doesn't apply our own overflow clip in the background phase.
      // Undo the scroll, since `inline_root_offset` is scrolled.
      PhysicalRect clip_rect = OverflowClipRect(*layout_box);
      clip_rect.Move(hit_test.inline_root_offset + PixelSnappedScrollOffset());
      if (!hit_test.location.Intersects(clip_rect)) {
        return false;
      }
    }
  } else if (hit_test.phase == HitTestPhase::kSelfBlockBackground) {
    return false;
  }

  if (!IsVisibleToHitTest(box_fragment_,
                          hit_test.result->GetHitTestRequest())) {
    return false;
  }

  // The self ink overflow of a line is its own rect here.
  const PhysicalOffset overflow_location = physical_offset;
  if (HitTestClippedOutByBorder(hit_test.location, overflow_location)) {
    return false;
  }

  const PhysicalRect bounds_rect(physical_offset, fragment.Size());
  const ComputedStyle& containing_box_style = box_fragment_.Style();
  if (HasBorderRadius(containing_box_style) &&
      !hit_test.location.Intersects(
          PixelSnappedContouredBorder(containing_box_style, bounds_rect))) {
    return false;
  }

  if (IsSvgText(cursor.ContainerFragment())) {
    return false;
  }

  // Now hit test ourselves.
  if (!hit_test.location.Intersects(bounds_rect)) {
    return false;
  }

  // Floats will be hit-tested in |kHitTestFloat| phase, but
  // |LayoutObject::HitTestAllPhases| does not try it if |kHitTestForeground|
  // succeeds. Pretend the location is not in this linebox if it hits floating
  // descendants. TODO(kojii): Computing this is redundant, consider
  // restructuring. Changing the caller logic isn't easy because currently
  // floats are in the bounds of line boxes only in NG.
  // No line says whether it has floats in it here, so each line asks, which
  // hits nothing in a line that has none.
  {
    DCHECK_NE(hit_test.phase, HitTestPhase::kFloat);
    HitTestResult result(
        HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
        hit_test.location);
    HitTestContext hit_test_float{HitTestPhase::kFloat, hit_test.location,
                                  hit_test.inline_root_offset, &result};
    if (HitTestChildren(hit_test_float, box_fragment_,
                        cursor.CursorForDescendants(), physical_offset)) {
      return false;
    }
  }

  // |physical_offset| is inside line, but
  //  * Outside of children
  //  * In child without no foreground descendant, e.g. block with size.
  if (fragment.IsBlockInInline()) {
    // "fast/events/ondragenter.html" reaches here.
    return false;
  }

  return hit_test.AddNodeToResultWithContentOffset(
      NodeForHitTest(fragment), box_fragment_, bounds_rect,
      physical_offset - cursor.Current().OffsetInContainerFragment());
}

bool BoxFragmentPainter::HitTestInlineChildBoxFragment(
    const HitTestContext& hit_test,
    const PhysicalBoxFragment& fragment,
    const InlineBackwardCursor& backward_cursor,
    const PhysicalOffset& physical_offset) {
  bool is_in_atomic_painting_pass;

  // Note: Floats should only be hit tested in the |kFloat| phase, so we
  // shouldn't enter a float when |phase| doesn't match. However, as floats may
  // scatter around in the entire inline formatting context, we should always
  // enter non-floating inline child boxes to search for floats in the
  // |kHitTestFloat| phase, unless the child box forms another context.
  if (fragment.IsFloating()) {
    if (hit_test.phase != HitTestPhase::kFloat) {
      return false;
    }
    is_in_atomic_painting_pass = true;
  } else {
    is_in_atomic_painting_pass = hit_test.phase == HitTestPhase::kForeground;
  }

  if (IsPaintedAtomically(fragment)) {
    if (!is_in_atomic_painting_pass) {
      return false;
    }
    return HitTestAllPhasesInFragment(fragment, hit_test.location,
                                      physical_offset, hit_test.result);
  }
  InlineCursor cursor(backward_cursor);
  const FragmentItem* item = cursor.Current().Item();
  DCHECK(item);
  DCHECK_EQ(item->BoxFragment(), &fragment);
  if (!MayIntersect(fragment, *hit_test.result, hit_test.location,
                    physical_offset)) {
    return false;
  }

  if (fragment.IsInlineBox()) {
    return BoxFragmentPainter(cursor, *item, fragment)
        .NodeAtPoint(hit_test, physical_offset);
  }

  DCHECK(fragment.IsBlockInInline());
  return BoxFragmentPainter(fragment).NodeAtPoint(hit_test, physical_offset);
}

bool BoxFragmentPainter::HitTestChildBoxItem(
    const HitTestContext& hit_test,
    const PhysicalBoxFragment& container,
    const FragmentItem& item,
    const InlineBackwardCursor& cursor) {
  DCHECK_EQ(&item, cursor.Current().Item());

  // Box fragments for SVG's inline boxes don't have correct geometries.
  const LayoutObject& layout_object = *item.GetLayoutObject();
  if (!layout_object.IsSVGInline()) {
    const PhysicalBoxFragment* child_fragment = item.BoxFragment();
    DCHECK(child_fragment);
    const PhysicalOffset child_offset =
        hit_test.inline_root_offset + item.OffsetInContainerFragment();
    return HitTestInlineChildBoxFragment(hit_test, *child_fragment, cursor,
                                         child_offset);
  }

  if (InlineCursor descendants = cursor.CursorForDescendants()) {
    if (HitTestItemsChildren(hit_test, container, descendants)) {
      return true;
    }
  }

  if (item.Style().UsedPointerEvents() != EPointerEvents::kBoundingBox) {
    return false;
  }
  // Now hit test ourselves.
  if (hit_test.phase != HitTestPhase::kForeground ||
      !IsVisibleToHitTest(item, hit_test.result->GetHitTestRequest())) {
    return false;
  }
  // In SVG <text>, we should not refer to the geometry of kBox
  // FragmentItems because they don't have final values.
  const PhysicalRect bounds_rect =
      PhysicalRect::EnclosingRect(layout_object.ObjectBoundingBox());
  return hit_test.location.Intersects(bounds_rect) &&
         hit_test.AddNodeToResultWithContentOffset(
             NodeForHitTest(layout_object), cursor.ContainerFragment(),
             bounds_rect, bounds_rect.offset);
}

bool BoxFragmentPainter::ShouldHitTestCulledInlineAncestors(
    const HitTestContext& hit_test,
    const FragmentItem& item) {
  if (hit_test.phase != HitTestPhase::kForeground) {
    return false;
  }
  if (item.Type() == FragmentItem::kLine) {
    return false;
  }
  if (hit_test.result->GetHitTestRequest().ListBased()) {
    // For list base hit test, we should include culled inline into list.
    // DocumentOrShadowRoot-prototype-elementFromPoint.html requires this.
    return true;
  }
  if (item.IsBlockInInline()) {
    // To handle, empty size <div>, we skip hit testing on culled inline box.
    // See "fast/events/ondragenter.html".
    //
    // Culled inline should be handled by item in another line for block-in-
    // inline, e.g. <span>a<div>b</div></span>.
    return false;
  }
  return true;
}

bool BoxFragmentPainter::HitTestItemsChildren(
    const HitTestContext& hit_test,
    const PhysicalBoxFragment& container,
    const InlineCursor& children) {
  DCHECK(children.HasRoot());
  std::optional<bool> hits_any_item;
  for (InlineBackwardCursor cursor(children); cursor;) {
    const FragmentItem* item = cursor.Current().Item();
    DCHECK(item);
    if (item->IsLayoutObjectDestroyedOrMoved()) [[unlikely]] {
      // TODO(crbug.com/1099613): This should not happen, as long as it is
      // really layout-clean.
      NOTREACHED();
    }

    // A replaced box of the normal flow that has a self-painting layer, which
    // Blink hit tests here by its layer, is stacked here, as only one of SVG
    // would not be.
    if (HasSelfPaintingLayer(*item)) {
      cursor.MoveToPreviousSibling();
      continue;
    }

    if (item->IsText()) {
      if (HitTestTextItem(hit_test, *item, cursor)) {
        return true;
      }
    } else if (item->Type() == FragmentItem::kLine) {
      const PhysicalLineBoxFragment* child_fragment = item->LineBoxFragment();
      if (child_fragment) {  // Top-level kLine items.
        const PhysicalOffset child_offset =
            hit_test.inline_root_offset + item->OffsetInContainerFragment();
        if (HitTestLineBoxFragment(hit_test, *child_fragment, cursor,
                                   child_offset)) {
          return true;
        }
      } else {  // Nested kLine items for ruby annotations.
        if (HitTestItemsChildren(hit_test, container,
                                 cursor.CursorForDescendants())) {
          return true;
        }
      }
    } else if (item->Type() == FragmentItem::kBox) {
      if (HitTestChildBoxItem(hit_test, container, *item, cursor)) {
        return true;
      }
    } else {
      NOTREACHED();
    }

    cursor.MoveToPreviousSibling();

    if (ShouldHitTestCulledInlineAncestors(hit_test, *item)) {
      if (!hits_any_item) {
        hits_any_item = HitsAnyItem(
            children,
            HitTestLocation(hit_test.location, -hit_test.inline_root_offset));
      }
      if (!*hits_any_item) {
        continue;
      }
      // Hit test culled inline boxes between |fragment| and its parent
      // fragment.
      const PhysicalOffset child_offset =
          hit_test.inline_root_offset + item->OffsetInContainerFragment();
      if (HitTestCulledInlineAncestors(*hit_test.result, container, children,
                                       *item, cursor.Current(),
                                       hit_test.location, child_offset)) {
        return true;
      }
    }
  }

  return false;
}

bool BoxFragmentPainter::HitTestFloatingChildItems(
    const HitTestContext& hit_test,
    const InlineCursor& children,
    const PhysicalOffset& accumulated_offset) {
  for (InlineBackwardCursor cursor(children); cursor;
       cursor.MoveToPreviousSibling()) {
    const FragmentItem* item = cursor.Current().Item();
    DCHECK(item);
    if (item->IsLayoutObjectDestroyedOrMoved()) [[unlikely]] {
      continue;
    }
    if (item->Type() == FragmentItem::kBox) {
      if (const PhysicalBoxFragment* child_box = item->BoxFragment()) {
        if (child_box->IsCSSBox() &&
            HasSelfPaintingLayer(*child_box->GetLayoutObject())) {
          continue;
        }

        const PhysicalOffset child_offset =
            accumulated_offset + item->OffsetInContainerFragment();
        if (child_box->IsFloating()) {
          if (HitTestAllPhasesInFragment(*child_box, hit_test.location,
                                         child_offset, hit_test.result)) {
            return true;
          }
          continue;
        }

        // Atomic inline is |IsPaintedAtomically|. |HitTestChildBoxFragment|
        // handles floating descendants in the |kHitTestForeground| phase.
        if (IsPaintedAtomically(*child_box)) {
          continue;
        }
        DCHECK(child_box->IsInlineBox() || child_box->IsBlockInInline());

        // If |child_box| is an inline box, look into descendants because inline
        // boxes do not have |HasFloatingDescendantsForPaint()| flag.
        if (!child_box->IsInlineBox()) {
          if (HitTestFloatingChildren(hit_test, *child_box, child_offset)) {
            return true;
          }
          continue;
        }
      }
      DCHECK(item->GetLayoutObject()->IsLayoutInline());
    } else if (item->Type() != FragmentItem::kLine) {
      continue;
    }

    InlineCursor descendants = cursor.CursorForDescendants();
    if (HitTestFloatingChildItems(hit_test, descendants, accumulated_offset)) {
      return true;
    }
  }

  return false;
}

bool BoxFragmentPainter::HitTestBlockChildren(
    HitTestResult& result,
    const HitTestLocation& hit_test_location,
    PhysicalOffset accumulated_offset,
    HitTestPhase phase) {
  if (phase == HitTestPhase::kDescendantBlockBackgrounds) {
    phase = HitTestPhase::kSelfBlockBackground;
  }
  auto children = box_fragment_.Children();
  for (const PhysicalFragmentLink& child : std::views::reverse(children)) {
    // Blink casts, as a block whose children are lines has their items,
    // which the hit test walks instead.
    const auto* block_child_ptr = DynamicTo<PhysicalBoxFragment>(child.get());
    if (!block_child_ptr) {
      continue;
    }
    const PhysicalBoxFragment& block_child = *block_child_ptr;
    if (block_child.IsLayoutObjectDestroyedOrMoved()) [[unlikely]] {
      continue;
    }
    const PhysicalOffset child_offset = accumulated_offset + child.offset;

    // A replaced box of the normal flow that starts a stacking context, which
    // Blink hit tests here by its layer, is stacked here, as only one of SVG
    // would not be.
    if (block_child.IsCSSBox() && block_child.GetLayoutObject() &&
        HasSelfPaintingLayer(*block_child.GetLayoutObject())) {
      continue;
    }
    if (block_child.IsFloating()) {
      continue;
    }

    if (IsPaintedAtomically(block_child)) {
      if (phase != HitTestPhase::kForeground) {
        continue;
      }
      if (!HitTestAllPhasesInFragment(block_child, hit_test_location,
                                      child_offset, &result)) {
        continue;
      }
    } else {
      if (!NodeAtPointInFragment(block_child, hit_test_location, child_offset,
                                 phase, &result)) {
        continue;
      }
    }

    if (result.InnerNode()) {
      return true;
    }

    if (Node* node = NodeForHitTest(block_child)) {
      result.SetNodeAndPosition(node, &block_child,
                                hit_test_location.Point() - accumulated_offset);
      return true;
    }

    // Our child may have been an anonymous-block, update the hit-test node
    // to include our node if needed.
    Node* node = NodeForHitTest(box_fragment_);
    if (!node) {
      return true;
    }

    // `accumulated_offset` includes the container's scroll offset, which
    // NodeAtPoint() added. See http://crbug.com/1268782
    result.SetNodeAndPosition(node, &box_fragment_,
                              hit_test_location.Point() - accumulated_offset -
                                  PixelSnappedScrollOffset());
    return true;
  }

  return false;
}

bool BoxFragmentPainter::HitTestFloatingChildren(
    const HitTestContext& hit_test,
    const PhysicalBoxFragment& container,
    const PhysicalOffset& accumulated_offset) {
  DCHECK_EQ(hit_test.phase, HitTestPhase::kFloat);

  if (const FragmentItems* items = container.Items()) {
    InlineCursor children(container, *items);
    if (HitTestFloatingChildItems(hit_test, children, accumulated_offset)) {
      return true;
    }
    // Even if this turned out to be an inline formatting context, we need to
    // continue walking the box fragment children now. If a float is
    // block-fragmented, it is resumed as a regular box fragment child, rather
    // than becoming a fragment item.
  }

  auto children = container.Children();
  for (const PhysicalFragmentLink& child : std::views::reverse(children)) {
    const PhysicalFragment& child_fragment = *child.fragment;
    if (child_fragment.IsLayoutObjectDestroyedOrMoved()) [[unlikely]] {
      continue;
    }
    if (child_fragment.IsCSSBox() &&
        HasSelfPaintingLayer(*child_fragment.GetLayoutObject())) {
      continue;
    }

    const PhysicalOffset child_offset = accumulated_offset + child.offset;

    const auto* box_child_fragment =
        DynamicTo<PhysicalBoxFragment>(&child_fragment);
    if (!box_child_fragment) {
      continue;
    }
    if (box_child_fragment->IsFloating()) {
      if (HitTestAllPhasesInFragment(*box_child_fragment, hit_test.location,
                                     child_offset, hit_test.result)) {
        return true;
      }
      continue;
    }

    if (IsPaintedAtomically(*box_child_fragment)) {
      continue;
    }

    if (box_child_fragment->HasNonVisibleOverflow()) {
      // We need to properly visit this fragment for hit-testing, rather than
      // jumping directly to its children (which is what we normally do when
      // looking for floats), in order to set up the clip rectangle.
      if (NodeAtPointInFragment(*box_child_fragment, hit_test.location,
                                child_offset, HitTestPhase::kFloat,
                                hit_test.result)) {
        return true;
      }
      continue;
    }

    if (HitTestFloatingChildren(hit_test, *box_child_fragment, child_offset)) {
      return true;
    }
  }
  return false;
}

bool BoxFragmentPainter::HitTestClippedOutByBorder(
    const HitTestLocation& hit_test_location,
    const PhysicalOffset& border_box_location) const {
  const ComputedStyle& style = box_fragment_.Style();
  PhysicalRect rect(PhysicalOffset(), box_fragment_.Size());
  rect.Move(border_box_location);
  return !hit_test_location.Intersects(PixelSnappedContouredBorder(
      style, rect, box_fragment_.SidesToInclude()));
}

PhysicalOffset BoxFragmentPainter::PixelSnappedScrollOffset() const {
  if (box_fragment_.IsScrollContainer()) {
    return ScrolledContentOffset(
        To<LayoutBox>(*box_fragment_.GetLayoutObject()));
  }
  return PhysicalOffset();
}

}  // namespace mitto
