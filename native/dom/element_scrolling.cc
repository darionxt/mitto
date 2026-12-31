// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All rights
// reserved.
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
// Copyright (C) 2006, 2007, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (c) 2010, Google Inc. All rights reserved.
// Copyright (C) 2008, 2011 Apple Inc. All Rights Reserved.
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
// Copyright (C) 2008, 2011 Apple Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// CSSOM View's members that scroll, and that say how far something has
// scrolled: Element's and Window's. A read or a scroll brings the document's
// style and layout up to date first, as Blink's members do.
//
// While nothing in a document has scrolled and no navigation is to scroll it,
// every offset is 0, whatever the layout, so a read then costs no layout. Many
// pages read scrollY as they load.
//
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollable_area.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollable_area.h

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/scroll_promise_resolver.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/window.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/outline_rects.h"
#include "mitto/layout/scroll_into_view_util.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/snap_selection_strategy.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/vector2d_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace {

// ScrollToOptions, in floats of CSS pixels.
struct ScrollRequest {
  std::optional<float> left;
  std::optional<float> top;
  ScrollBehavior behavior = ScrollBehavior::kAuto;
  // Element::setScrollLeft() and setScrollTop(), which look for where a box
  // snaps to from the very offset, before anything rounds it. The viewport
  // takes them for a scrollTo().
  bool is_setter = false;
};

// ScrollableArea::NormalizeNonFiniteScroll(): 0 for a number that is not
// finite as a float.
float ToFiniteFloat(double value) {
  return base::IsValueInRangeForNumericType<float>(value)
             ? static_cast<float>(value)
             : 0.f;
}

// ScrollableArea::V8EnumToScrollBehavior().
ScrollBehavior ToScrollBehavior(std::u16string_view behavior) {
  if (behavior == u"smooth") {
    return ScrollBehavior::kSmooth;
  }
  return behavior == u"instant" ? ScrollBehavior::kInstant
                                : ScrollBehavior::kAuto;
}

ScrollRequest ToRequest(const bindings::ScrollToOptions& options) {
  return {.left = options.left.transform(ToFiniteFloat),
          .top = options.top.transform(ToFiniteFloat),
          .behavior = ToScrollBehavior(options.behavior)};
}

bindings::ScrollToOptions OptionsOf(double x, double y) {
  bindings::ScrollToOptions options;
  options.left = x;
  options.top = y;
  return options;
}

// The promise of a scroll that a script asks for, for the member's call.
ScrollPromiseResolver& MakeScrollPromiseResolver() {
  return *bindings::MakeGarbageCollected<ScrollPromiseResolver>();
}

// Whether something in `document` may be scrolled, or be so after its next
// layout. If so, its layout is up to date. If not, the boxes that it may have
// are, since a style that a script changes starts its transitions at such a
// read. The layout is that for a read of `element` if there is one.
bool UpdateIfScrolled(Document& document, const Element* element = nullptr) {
  const auto update_layout = [&] {
    if (element) {
      document.UpdateStyleAndLayoutForNode(*element);
    } else {
      document.UpdateStyleAndLayoutInAnyFrame();
    }
  };
  const FrameScrolling* const frame_scrolling =
      document.ExistingFrameScrolling();
  const NavigationScroll* const navigation_scroll =
      document.ExistingNavigationScroll();
  if ((frame_scrolling && frame_scrolling->HasScrolled()) ||
      (navigation_scroll && navigation_scroll->AwaitsLayout())) {
    update_layout();
    return true;
  }
  if (document.GetLayoutView() || document.MayScrollSnap()) {
    document.UpdateStyleAndLayoutTree();
  }
  if (document.HasScrollSnapping()) {
    // The layout may be what scrolls.
    update_layout();
    return true;
  }
  return false;
}

// How far the viewport of `document` has scrolled, in CSS pixels.
gfx::Vector2dF ViewportScrollOffset(const Document& document) {
  const LayoutView* const view = document.GetLayoutView();
  const ScrollableArea* const area = view ? view->GetScrollableArea() : nullptr;
  if (!area) {
    return gfx::Vector2dF();
  }
  const float zoom = AdjustForAbsoluteZoom::GetAbsoluteZoom(*view);
  const ScrollOffset& offset = area->GetScrollOffset();
  return gfx::Vector2dF(AdjustForAbsoluteZoom::AdjustScroll(offset.x(), zoom),
                        AdjustForAbsoluteZoom::AdjustScroll(offset.y(), zoom));
}

// The same of what `element` scrolls.
gfx::Vector2dF ScrollOffsetOf(const Element& element) {
  const Document& document = element.GetDocument();
  if (document.ScrollingElementNoLayout() == &element) {
    return ViewportScrollOffset(document);
  }
  const LayoutBox* const box = element.GetLayoutBoxForScrolling();
  const ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr;
  if (!area) {
    return gfx::Vector2dF();
  }
  const float zoom = box->Style().EffectiveZoom();
  const ScrollOffset& offset = area->GetScrollOffset();
  return gfx::Vector2dF(AdjustForAbsoluteZoom::AdjustScroll(offset.x(), zoom),
                        AdjustForAbsoluteZoom::AdjustScroll(offset.y(), zoom));
}

// Element::ScrollLayoutBoxTo(), and ScrollFrameTo() for the viewport's box: to
// the offset that `request` gives, and along an axis that it does not name to
// where the box is.
void ScrollBoxTo(LayoutBox& box,
                 float zoom,
                 const ScrollRequest& request,
                 ScrollableArea::ScrollCallback on_finish) {
  ScrollableArea& area = box.EnsureScrollableArea();
  ScrollOffset offset = area.GetScrollOffset();
  if (request.left) {
    offset.set_x(*request.left * zoom);
  }
  if (request.top) {
    offset.set_y(*request.top * zoom);
  }
  if (!request.is_setter || area.IsViewport()) {
    // SnapScrollOffsetToPhysicalPixels().
    offset = ScrollOffset(gfx::ToRoundedVector2d(offset));
  }
  const std::optional<ScrollOffset> snapped_offset =
      area.SnapAndSetTarget(*SnapSelectionStrategy::CreateForEndPosition(
          area.ScrollOffsetToPosition(offset),
          /*scrolled_x=*/request.left.has_value(),
          /*scrolled_y=*/request.top.has_value()));
  area.SetProgrammaticScrollOffset(snapped_offset.value_or(offset),
                                   request.behavior, std::move(on_finish));
}

// The same for ScrollLayoutBoxBy() and ScrollFrameBy().
void ScrollBoxBy(LayoutBox& box,
                 float zoom,
                 const ScrollRequest& request,
                 ScrollableArea::ScrollCallback on_finish) {
  ScrollableArea& area = box.EnsureScrollableArea();
  gfx::Vector2dF displacement(request.left.value_or(0),
                              request.top.value_or(0));
  displacement.Scale(zoom);
  const std::optional<ScrollOffset> snapped_offset =
      area.SnapAndSetTarget(*SnapSelectionStrategy::CreateForDisplacement(
          area.ScrollOffsetToPosition(area.GetScrollOffset()), displacement));
  area.SetProgrammaticScrollOffset(
      snapped_offset.value_or(area.GetScrollOffset() + displacement),
      request.behavior, std::move(on_finish),
      ScrollSourceType::kRelativeScroll);
}

using ScrollBox = void(LayoutBox& box,
                       float zoom,
                       const ScrollRequest& request,
                       ScrollableArea::ScrollCallback on_finish);

// Reports the call named `member` if what it scrolls may not reach as far as
// in Chrome.
void ReportIfKnownGapOfLayout(const Document& document,
                              std::string_view member) {
  const LayoutView* const view = document.GetLayoutView();
  if (view && view->HasStandInLayout()) {
    FrameScrolling::ReportKnownGap(member);
  }
}

// The viewport of `document`, which nothing scrolls while it has no box.
void ScrollViewport(const Document& document,
                    ScrollBox& scroll,
                    const ScrollRequest& request,
                    ScrollableArea::ScrollCallback on_finish) {
  if (LayoutView* const view = document.GetLayoutView()) {
    scroll(*view, AdjustForAbsoluteZoom::GetAbsoluteZoom(*view), request,
           std::move(on_finish));
  }
}

// ScrollLogicalPosition of a script's options. An axis has `auto_position` for
// `auto`: ResolveAutoAlignment(), as `scroll-snap-align` decides nothing while
// Blink's ScrollIntoViewAlignAuto is off.
scroll_into_view_util::LogicalPosition ToLogicalPosition(
    std::u16string_view position,
    scroll_into_view_util::LogicalPosition auto_position) {
  using scroll_into_view_util::LogicalPosition;
  if (position == u"start") {
    return LogicalPosition::kStart;
  }
  if (position == u"center") {
    return LogicalPosition::kCenter;
  }
  if (position == u"end") {
    return LogicalPosition::kEnd;
  }
  return position == u"nearest" ? LogicalPosition::kNearest : auto_position;
}

// CreateScrollIntoViewParams(), for an element of the style.
ScrollIntoViewParams ToParams(const bindings::ScrollIntoViewOptions& options,
                              const ComputedStyle& style) {
  using scroll_into_view_util::LogicalPosition;
  const LogicalPosition block_position =
      ToLogicalPosition(options.block, LogicalPosition::kStart);
  const LogicalPosition inline_position =
      ToLogicalPosition(options.inline_position, LogicalPosition::kNearest);
  const auto align = [&](PhysicalAxis axis) {
    return scroll_into_view_util::ResolveToPhysicalAlignment(
        inline_position, block_position, axis, style);
  };
  return {.align_x = align(PhysicalAxis::kHorizontal),
          .align_y = align(PhysicalAxis::kVertical),
          .behavior = ToScrollBehavior(options.behavior),
          .include_self = false,
          .only_nearest_container = options.container == u"nearest"};
}

// Element::InActiveDocument().
bool InActiveDocument(const Element& element) {
  return element.IsConnected() &&
         element.GetDocument().IsCurrentDocumentOfItsWindow();
}

bool IsTextField(const Element& element) {
  return element.HasHTMLTagName(u"input") &&
         static_cast<const HTMLInputElement&>(element)
             .GetInputType()
             .IsTextFieldInputType();
}

// What scrolls for `element`: the viewport or its box, for the call named
// `member`.
void ScrollElement(Element& element,
                   ScrollBox& scroll,
                   const ScrollRequest& request,
                   std::string_view member,
                   ScrollableArea::ScrollCallback on_finish) {
  Document& document = element.GetDocument();
  document.UpdateStyleAndLayoutForNode(element);
  ReportIfKnownGapOfLayout(document, member);
  if (document.ScrollingElementNoLayout() == &element) {
    ScrollViewport(document, scroll, request, std::move(on_finish));
  } else if (LayoutBox* const box = element.GetLayoutBoxForScrolling()) {
    scroll(*box, box->Style().EffectiveZoom(), request, std::move(on_finish));
  }
}

}  // namespace

uint32_t Element::SnapAreaId() {
  static uint32_t last_id = 0;
  if (!snap_area_id_) {
    snap_area_id_ = ++last_id;
  }
  return snap_area_id_;
}

void Element::UpdateFocusDataOfSnapContainers() {
  if (!GetDocument().MayScrollSnap()) {
    return;
  }
  for (Element* element = UserActionElementParent(); element;
       element = element->UserActionElementParent()) {
    const LayoutBox* const box = element->GetLayoutBoxForScrolling();
    if (box && box->GetScrollableArea()) {
      box->GetScrollableArea()->UpdateFocusDataForSnapAreas();
    }
  }
}

LayoutBox* Element::GetLayoutBoxForScrolling() const {
  // HTMLInputElement::GetLayoutBoxForScrolling(): a text field's inner editor
  // scrolls.
  if (IsTextField(*this)) {
    if (const Element* const inner_editor =
            static_cast<const HTMLInputElement*>(this)->InnerEditorElement()) {
      return DynamicTo<LayoutBox>(inner_editor->GetLayoutObject());
    }
  }
  LayoutBox* box = DynamicTo<LayoutBox>(GetLayoutObject());
  if (box) {
    box = box->ContentLayoutBox();
  }
  return box && box->IsScrollContainer() ? box : nullptr;
}

double Element::ScrollLeft() {
  return InActiveDocument(*this) && UpdateIfScrolled(GetDocument(), this)
             ? ScrollOffsetOf(*this).x()
             : 0;
}

double Element::ScrollTop() {
  return InActiveDocument(*this) && UpdateIfScrolled(GetDocument(), this)
             ? ScrollOffsetOf(*this).y()
             : 0;
}

void Element::SetScrollLeft(double left) {
  if (InActiveDocument(*this)) {
    ScrollElement(
        *this, ScrollBoxTo, {.left = ToFiniteFloat(left), .is_setter = true},
        "Element.prototype.scrollLeft", ScrollableArea::ScrollCallback());
  }
}

void Element::SetScrollTop(double top) {
  if (InActiveDocument(*this)) {
    ScrollElement(
        *this, ScrollBoxTo, {.top = ToFiniteFloat(top), .is_setter = true},
        "Element.prototype.scrollTop", ScrollableArea::ScrollCallback());
  }
}

v8::Local<v8::Promise> Element::ScrollTo(double x, double y) {
  return ScrollTo(OptionsOf(x, y));
}

v8::Local<v8::Promise> Element::ScrollTo(
    const bindings::ScrollToOptions& options) {
  ScrollPromiseResolver& resolver = MakeScrollPromiseResolver();
  if (InActiveDocument(*this)) {
    ScrollElement(*this, ScrollBoxTo, ToRequest(options),
                  "Element.prototype.scrollTo",
                  resolver.CreateScrollCallback());
  }
  return resolver.CreateScriptPromise();
}

v8::Local<v8::Promise> Element::ScrollBy(double x, double y) {
  return ScrollBy(OptionsOf(x, y));
}

v8::Local<v8::Promise> Element::ScrollBy(
    const bindings::ScrollToOptions& options) {
  ScrollPromiseResolver& resolver = MakeScrollPromiseResolver();
  if (InActiveDocument(*this)) {
    ScrollElement(*this, ScrollBoxBy, ToRequest(options),
                  "Element.prototype.scrollBy",
                  resolver.CreateScrollCallback());
  }
  return resolver.CreateScriptPromise();
}

v8::Local<v8::Promise> Element::ScrollIntoView(
    const bindings::ScrollIntoViewOptionsOrBoolean& arg) {
  ScrollPromiseResolver& resolver = MakeScrollPromiseResolver();
  bindings::ScrollIntoViewOptions options;
  if (const bool* const align_to_top = std::get_if<bool>(&arg)) {
    options.block = *align_to_top ? u"start" : u"end";
    options.inline_position = u"nearest";
  } else {
    options = std::get<bindings::ScrollIntoViewOptions>(arg);
  }
  // scrollIntoViewWithOptions().
  if (InActiveDocument(*this)) {
    if (DisplayLockDocumentState* const locks =
            GetDocument().GetDisplayLockDocumentState()) {
      locks->ActivateDisplayLocksAround(*this);
    }
    GetDocument().UpdateStyleAndLayoutForNode(*this);
    // The style that the element computes, as the root's box has the writing
    // mode and the direction of the body.
    if (GetLayoutObject() &&
        ScrollIntoViewNoVisualUpdate(ToParams(options, *GetComputedStyle()),
                                     &resolver)) {
      FrameScrolling::ReportKnownGap("Element.prototype.scrollIntoView");
    }
  }
  return resolver.CreateScriptPromise();
}

void Element::ScrollIntoViewIfNeeded(std::optional<bool> center_if_needed) {
  if (!InActiveDocument(*this)) {
    return;
  }
  GetDocument().UpdateStyleAndLayoutForNode(*this);
  const bool is_known_gap = center_if_needed.value_or(true)
                                ? ScrollRectToVisible(ScrollIntoViewParams())
                                : ScrollToNearestEdge();
  if (is_known_gap) {
    FrameScrolling::ReportKnownGap("Element.prototype.scrollIntoViewIfNeeded");
  }
}

bool Element::ScrollToNearestEdge() {
  if (!InActiveDocument(*this)) {
    return false;
  }
  GetDocument().UpdateStyleAndLayoutForNode(*this);
  return ScrollRectToVisible({.align_x = ScrollAlignment::ToEdgeIfNeeded(),
                              .align_y = ScrollAlignment::ToEdgeIfNeeded()});
}

bool Element::ScrollIntoViewNoVisualUpdate(const ScrollIntoViewParams& params,
                                           ScrollPromiseResolver* resolver) {
  if (!GetLayoutObject() || IsInOpenContentOfHidden(*this)) {
    return false;
  }
  const bool is_known_gap = ScrollRectToVisible(params, resolver);
  // Avoid creating a starting point before the first sequential focus
  // navigation.
  Document& document = GetDocument();
  if (document.FocusedElement() ||
      document.HasSequentialFocusNavigationStartingPoint()) {
    document.SetSequentialFocusNavigationStartingPoint(this);
  }
  return is_known_gap;
}

bool Element::ScrollRectToVisible(const ScrollIntoViewParams& params,
                                  ScrollPromiseResolver* resolver) {
  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  // Node::BoundingBoxForScrollIntoView().
  return scroll_into_view_util::ScrollRectToVisible(
      *layout_object,
      AbsoluteBoundingBoxRectHandlingEmptyInline(*layout_object), params,
      resolver);
}

double Window::ScrollX() {
  return !LostFrame() && UpdateIfScrolled(*Document())
             ? ViewportScrollOffset(*Document()).x()
             : 0;
}

double Window::ScrollY() {
  return !LostFrame() && UpdateIfScrolled(*Document())
             ? ViewportScrollOffset(*Document()).y()
             : 0;
}

v8::Local<v8::Promise> Window::ScrollTo(double x, double y) {
  return ScrollTo(OptionsOf(x, y));
}

v8::Local<v8::Promise> Window::ScrollTo(
    const bindings::ScrollToOptions& options) {
  ScrollPromiseResolver& resolver = MakeScrollPromiseResolver();
  if (!LostFrame()) {
    mitto::Document& document = *Document();
    // It is only necessary to have an up-to-date layout if the position may be
    // clamped, which is never the case for (0, 0). There it stays while
    // nothing has scrolled and nothing is about to, and no layout is to scroll
    // it.
    const FrameScrolling* const frame_scrolling =
        document.ExistingFrameScrolling();
    const bool may_be_clamped = options.left != 0 || options.top != 0;
    if (may_be_clamped) {
      document.UpdateStyleAndLayout();
      ReportIfKnownGapOfLayout(document, "Window.prototype.scrollTo");
    }
    if (may_be_clamped ||
        (document.MayScrollSnap() && document.DidFirstLayout()) ||
        (frame_scrolling && (frame_scrolling->HasScrolled() ||
                             frame_scrolling->HasAnimatingScrollableAreas()))) {
      ScrollViewport(document, ScrollBoxTo, ToRequest(options),
                     resolver.CreateScrollCallback());
    } else if (Element* const root = document.DocumentElement()) {
      // It counts as a scroll all the same: no scroll-initial-target moves the
      // viewport after it.
      root->SetHasBeenExplicitlyScrolled();
    }
  }
  return resolver.CreateScriptPromise();
}

v8::Local<v8::Promise> Window::ScrollBy(double x, double y) {
  return ScrollBy(OptionsOf(x, y));
}

v8::Local<v8::Promise> Window::ScrollBy(
    const bindings::ScrollToOptions& options) {
  ScrollPromiseResolver& resolver = MakeScrollPromiseResolver();
  if (!LostFrame()) {
    Document()->UpdateStyleAndLayout();
    ReportIfKnownGapOfLayout(*Document(), "Window.prototype.scrollBy");
    ScrollViewport(*Document(), ScrollBoxBy, ToRequest(options),
                   resolver.CreateScrollCallback());
  }
  return resolver.CreateScriptPromise();
}

}  // namespace mitto
