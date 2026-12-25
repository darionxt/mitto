// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2016 The Chromium Authors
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

#include "mitto/layout/box_fragment_painter.h"

#include <algorithm>
#include <ranges>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_box_types.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

// ComputedStyle::HasBorderShape().
bool HasBorderShape(const ComputedStyle& style) {
  return !!style.BorderShape();
}

// CalcRadiiFor() in contoured_border_geometry.cc, of a box with all its sides.
FloatRoundedRect::Radii CalcRadiiFor(const ComputedStyle& style,
                                     const gfx::SizeF& size) {
  return {
      .top_left = !style.CornerTopLeftShape().IsDegenerate()
                      ? SizeForLengthSize(style.BorderTopLeftRadius(), size)
                      : gfx::SizeF(),
      .top_right = !style.CornerTopRightShape().IsDegenerate()
                       ? SizeForLengthSize(style.BorderTopRightRadius(), size)
                       : gfx::SizeF(),
      .bottom_left =
          !style.CornerBottomLeftShape().IsDegenerate()
              ? SizeForLengthSize(style.BorderBottomLeftRadius(), size)
              : gfx::SizeF(),
      .bottom_right =
          !style.CornerBottomRightShape().IsDegenerate()
              ? SizeForLengthSize(style.BorderBottomRightRadius(), size)
              : gfx::SizeF(),
  };
}

// ComputeContouredBorderFromStyle() in contoured_border_geometry.cc, short of
// the curvature of corner shapes, and so of the radii that concave ones keep
// apart.
FloatRoundedRect ComputeRoundedBorderFromStyle(
    const ComputedStyle& style,
    const gfx::RectF& border_rect,
    const PhysicalSize& physical_size_for_radii) {
  FloatRoundedRect rounded_rect(border_rect);
  if (HasBorderRadius(style)) {
    rounded_rect.SetRadii(
        CalcRadiiFor(style, gfx::SizeF(physical_size_for_radii)));
    rounded_rect.ConstrainRadii();
  }
  return rounded_rect;
}

// ContouredBorderGeometry::PixelSnappedContouredBorderWithOutsets().
FloatRoundedRect PixelSnappedRoundedBorderWithOutsets(
    const ComputedStyle& style,
    const PhysicalRect& border_rect,
    const PhysicalBoxStrut& outsets) {
  PhysicalRect rect_with_outsets = border_rect;
  rect_with_outsets.Expand(outsets);
  rect_with_outsets.size.ClampNegativeToZero();

  // The standard ToPixelSnappedRect(const PhysicalRect&) will not
  // let small sizes snap to zero, but that has the side effect here of
  // preventing an inner border for a very thin element from snapping to
  // zero size as occurs when a unit width border is applied to a sub-pixel
  // sized element. So round without forcing non-near-zero sizes to one.
  FloatRoundedRect rounded_rect(gfx::RectF(gfx::Rect(
      ToRoundedPoint(rect_with_outsets.offset),
      gfx::Size(SnapSizeToPixelAllowingZero(rect_with_outsets.Width(),
                                            rect_with_outsets.X()),
                SnapSizeToPixelAllowingZero(rect_with_outsets.Height(),
                                            rect_with_outsets.Y())))));

  if (HasBorderRadius(style)) {
    FloatRoundedRect pixel_snapped_rounded_border =
        PixelSnappedRoundedBorder(style, border_rect);
    pixel_snapped_rounded_border.Outset(gfx::OutsetsF(outsets));
    rounded_rect.SetRadii(pixel_snapped_rounded_border.GetRadii());
  }
  return rounded_rect;
}

// LayoutObject::VisibleToHitTestRequest().
bool VisibleToHitTestRequest(const LayoutObject& object,
                             const HitTestRequest& request) {
  return object.Style().Visibility() == EVisibility::kVisible &&
         (request.IgnorePointerEventsNone() ||
          object.Style().UsedPointerEvents() != EPointerEvents::kNone);
}

// Nothing here lays out text-overflow or line-clamp, which would hide boxes
// that a line has no room for.
bool IsVisibleToPaint(const PhysicalFragment& fragment,
                      const ComputedStyle& style) {
  if (style.Visibility() != EVisibility::kVisible) {
    auto display = style.Display();
    // Hidden section/row backgrounds still paint into cells.
    if (display != EDisplay::kTableRowGroup && display != EDisplay::kTableRow &&
        display != EDisplay::kTableColumn &&
        display != EDisplay::kTableColumnGroup) {
      return false;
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
    if (box->IsLayoutBlock()) {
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
  if (result.GetHitTestRequest().IsHitTestVisualOverflow()) [[unlikely]] {
    return true;
  }
  PhysicalRect overflow_box(PhysicalOffset(), box->StitchedSize());
  if (HasHitTestableOverflow(*box)) {
    if (!ShouldClipOverflowAlongEitherAxis(*box)) {
      return true;
    }
    overflow_box.Unite(OverflowClipRect(*box));
  }
  overflow_box.Move(accumulated_offset);
  return hit_test_location.Intersects(overflow_box);
}

bool HasBorderRadius(const ComputedStyle& style) {
  if (HasBorderShape(style)) {
    return false;
  }
  return !style.BorderTopLeftRadius().Width().IsZero() ||
         !style.BorderTopRightRadius().Width().IsZero() ||
         !style.BorderBottomLeftRadius().Width().IsZero() ||
         !style.BorderBottomRightRadius().Width().IsZero();
}

FloatRoundedRect PixelSnappedRoundedBorder(const ComputedStyle& style,
                                           const PhysicalRect& border_rect) {
  return ComputeRoundedBorderFromStyle(
      style, gfx::RectF(ToPixelSnappedRect(border_rect)), border_rect.size);
}

FloatRoundedRect PixelSnappedRoundedInnerBorder(
    const ComputedStyle& style,
    const PhysicalRect& border_rect) {
  return PixelSnappedRoundedBorderWithOutsets(
      style, border_rect,
      PhysicalBoxStrut::FromInts(
          -style.BorderTopWidth(), -style.BorderRightWidth(),
          -style.BorderBottomWidth(), -style.BorderLeftWidth()));
}

Node* NodeForHitTest(const LayoutObject& object) {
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
  if (fragment.IsFragmentainerBox() || !fragment.GetLayoutObject()) {
    return nullptr;
  }
  return NodeForHitTest(*fragment.GetLayoutObject());
}

void UpdateHitTestResult(const LayoutObject& object,
                         HitTestResult& result,
                         const PhysicalOffset& point) {
  if (result.InnerNode()) {
    return;
  }

  if (!object.IsLayoutView()) {
    if (Node* node = NodeForHitTest(object)) {
      result.SetNodeAndPosition(node, point);
    }
    return;
  }

  // LayoutView::UpdateHitTestResult(). Nothing scrolls yet, so the view's
  // scroll offset is 0.
  Node* const node = object.GetDocument().DocumentElement();
  if (!node) {
    return;
  }
  PhysicalOffset adjusted_point = point;
  if (const auto* layout_box = DynamicTo<LayoutBox>(node->GetLayoutObject())) {
    adjusted_point -= layout_box->PhysicalLocation();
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

bool BoxFragmentPainter::NodeAtPoint(HitTestResult& result,
                                     const HitTestLocation& hit_test_location,
                                     const PhysicalOffset& physical_offset,
                                     HitTestPhase phase) {
  HitTestContext hit_test{phase, hit_test_location, physical_offset, &result};
  return NodeAtPoint(hit_test, physical_offset);
}

bool BoxFragmentPainter::NodeAtPoint(const HitTestContext& hit_test,
                                     const PhysicalOffset& physical_offset) {
  const PhysicalBoxFragment& fragment = box_fragment_;
  // Creating a BoxFragmentPainter is a significant cost, especially in broad
  // trees. Should check before getting here, whether the fragment might
  // intersect or not.
  DCHECK(MayIntersect(fragment, *hit_test.result, hit_test.location,
                      physical_offset));

  if (!fragment.IsFirstForNode()) {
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
          PixelSnappedRoundedInnerBorder(style, bounds_rect));
    }
  }

  // Nothing scrolls yet, so what is in a scroll container is where it would be
  // in another box.
  if (!skip_children && HitTestChildren(hit_test, physical_offset)) {
    return true;
  }

  if (!hit_test.result->GetHitTestRequest().IsHitTestVisualOverflow()) {
    // Check if the location is outside any border-radius.
    if (HasBorderRadius(style)) {
      if (HitTestClippedOutByBorder(hit_test.location, physical_offset)) {
        return false;
      }
    }
  }

  bool hit_test_self = IsInSelfHitTestingPhase(fragment, hit_test.phase);
  if (hit_test_self) {
    // Table row and table section are never a hit target for regular hit test,
    // but they are targets when testing for occlusion.
    if (fragment.IsTableRow() || fragment.IsTableSection()) {
      hit_test_self =
          hit_test.result->GetHitTestRequest().IsHitTestVisualOverflow();
    }
  }

  // Now hit test ourselves. Only a fragment of an inline box can be opaque to
  // hit testing, which nothing here lays out.
  if (hit_test_self) {
    if (!IsVisibleToHitTest(fragment, hit_test.result->GetHitTestRequest()))
        [[unlikely]] {
      return false;
    }
  }
  if (hit_test_self) {
    // A hit test of visual overflow would hit where the box's ink overflow
    // is, which no hit test here asks for.
    PhysicalRect bounds_rect(physical_offset, size);
    // TODO(kojii): Don't have good explanation why only inline box needs to
    // snap, but matches to legacy and fixes crbug.com/976606.
    if (fragment.IsInlineBox()) {
      bounds_rect = PhysicalRect(ToPixelSnappedRect(bounds_rect));
    }
    if (hit_test.location.Intersects(bounds_rect)) {
      if (UpdateHitTestResultForView(bounds_rect, hit_test)) {
        return true;
      }
      if (hit_test.AddNodeToResult(NodeForHitTest(fragment), &box_fragment_,
                                   bounds_rect, physical_offset)) {
        return true;
      }
    }
  }

  return false;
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
  // Nothing scrolls yet, so the offset of what is in the document element is
  // that of its box.
  return hit_test.AddNodeToResult(element, To<PhysicalBoxFragment>(it->get()),
                                  bounds_rect, it->Offset());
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
  // The lines of an inline formatting context are empty here, so nothing in
  // them is hit. Floats may be in the boxes inside this one, which Blink
  // first asks of the fragment, to save the walk.
  if (hit_test.phase == HitTestPhase::kFloat) {
    return HitTestFloatingChildren(hit_test, box_fragment_, accumulated_offset);
  }
  return HitTestBlockChildren(*hit_test.result, hit_test.location,
                              accumulated_offset, hit_test.phase);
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
    // A line box is here among the boxes of a block, which a block with
    // inline content has in Blink in its fragment items instead.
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

    // Nothing scrolls yet, so the scroll offset is 0.
    result.SetNodeAndPosition(node, &box_fragment_,
                              hit_test_location.Point() - accumulated_offset);
    return true;
  }

  return false;
}

bool BoxFragmentPainter::HitTestFloatingChildren(
    const HitTestContext& hit_test,
    const PhysicalBoxFragment& container,
    const PhysicalOffset& accumulated_offset) {
  DCHECK_EQ(hit_test.phase, HitTestPhase::kFloat);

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
  return !hit_test_location.Intersects(PixelSnappedRoundedBorder(style, rect));
}

}  // namespace mitto
