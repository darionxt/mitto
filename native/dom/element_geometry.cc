// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSOM View's members of Element, HTMLElement and HTMLImageElement that read
// the geometry of boxes, as Blink's give them: each brings the document's
// style and layout up to date first, maps the box through
// layout/map_coordinates.h, and divides by the zoom, which holds the scale of
// the Machine's display, so that a page reads what Chrome would give at that
// scale.
//
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_image_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/image_input_type.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/layout/forms/layout_fieldset.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollable_area.cc

#include "mitto/dom/element_geometry.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/forms/layout_fieldset.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Document::UpdateStyleAndLayoutTreeForElement(): the same for the styles and
// the boxes alone. Blink's brings the boxes up to date too, where the
// Document's of that name updates the element's style alone.
void UpdateStyleAndLayoutTreeForNode(const Node& node) {
  if (node.IsConnected()) {
    node.GetDocument().UpdateStyleAndLayoutTree();
  }
}

// Whether the geometry that layout gives `layout_object` may not be Chrome's:
// once a box of the document is laid out by what only stands in for its kind
// of layout, as one with columns is.
bool IsKnownGapOfLayout(const LayoutObject& layout_object) {
  return layout_object.View()->HasStandInLayout();
}

// The same when what `member` reads off the box of `element` may not be
// Chrome's.
void ReportIfKnownGapOfLayout(const Element& element, std::string_view member) {
  if (const LayoutObject* const layout_object = element.GetLayoutObject();
      layout_object && IsKnownGapOfLayout(*layout_object)) {
    ReportKnownGapOfGeometry(member);
  }
}

// Whether `layout_object`, or a box that it is in, has a motion path that the
// mappings do not follow as Chrome does.
bool IsOnKnownGapOfMotionPath(const LayoutObject& layout_object) {
  for (const LayoutObject* object = &layout_object;
       object && !object->IsLayoutView(); object = object->Parent()) {
    if (HasKnownGapOfMotionPath(*object)) {
      return true;
    }
  }
  return false;
}

const LayoutBox* GetLayoutBox(const Element& element) {
  return DynamicTo<LayoutBox>(element.GetLayoutObject());
}

const LayoutBoxModelObject* GetLayoutBoxModelObject(const Element& element) {
  return DynamicTo<LayoutBoxModelObject>(element.GetLayoutObject());
}

// Element::PhysicalClientRect(): the padding box, and of a text field the
// content box in the inline axis, as text fields clip their text there.
PhysicalRect PhysicalClientRect(const LayoutBox& box) {
  PhysicalRect rect = box.PhysicalPaddingBoxRect();
  if (!box.IsTextField()) {
    return rect;
  }
  const PhysicalRect content_rect = PhysicalContentBoxRect(box);
  if (box.IsHorizontalWritingMode()) {
    rect.offset.left = content_rect.offset.left;
    rect.size.width = content_rect.size.width;
  } else {
    rect.offset.top = content_rect.offset.top;
    rect.size.height = content_rect.size.height;
  }
  return rect;
}

// The scroll size of `box`, which HTMLInputElement's scrollWidth() and
// scrollHeight() take for a text field from the box of its inner editor: its
// scroll size, with what the field's client rect has around it. That of a
// fieldset is its content's, as LayoutFieldset::ScrollWidth() and
// ScrollHeight() have it.
const LayoutBox* InnerEditorBoxOfTextField(const LayoutBox& box) {
  if (!box.IsTextField()) {
    return nullptr;
  }
  const Element* const inner_editor =
      static_cast<const HTMLInputElement*>(box.GetElement())
          ->InnerEditorElement();
  return inner_editor ? GetLayoutBox(*inner_editor) : nullptr;
}
LayoutUnit ScrollWidthOfBox(const LayoutBox& box) {
  if (const auto* const fieldset = DynamicTo<LayoutFieldset>(box)) {
    return mitto::ScrollWidth(*fieldset->FindAnonymousFieldsetContentBox());
  }
  const LayoutBox* const editor_box = InnerEditorBoxOfTextField(box);
  if (!editor_box) {
    return mitto::ScrollWidth(box);
  }
  const LayoutUnit adjustment = PhysicalClientRect(box).Width() -
                                editor_box->PhysicalPaddingBoxRect().Width();
  return mitto::ScrollWidth(*editor_box) + adjustment;
}
LayoutUnit ScrollHeightOfBox(const LayoutBox& box) {
  if (const auto* const fieldset = DynamicTo<LayoutFieldset>(box)) {
    return mitto::ScrollHeight(*fieldset->FindAnonymousFieldsetContentBox());
  }
  const LayoutBox* const editor_box = InnerEditorBoxOfTextField(box);
  if (!editor_box) {
    return mitto::ScrollHeight(box);
  }
  const LayoutUnit adjustment = PhysicalClientRect(box).Height() -
                                editor_box->PhysicalPaddingBoxRect().Height();
  return mitto::ScrollHeight(*editor_box) + adjustment;
}

// Element::IsViewportScrollElement(): the element whose client size is the
// viewport's.
bool IsViewportScrollElement(const Element& element) {
  const Document& document = element.GetDocument();
  const bool quirks_mode = document.InQuirksMode();
  return (!quirks_mode && document.DocumentElement() == &element) ||
         (quirks_mode && element.IsHTMLElement() &&
          document.Body() == &element);
}

// The size of the viewport of `document` without its scrollbars, in CSS pixels,
// or nullopt if it has no viewport.
std::optional<gfx::Size> ClientSizeOfViewport(const Document& document) {
  gfx::Size size;
  float zoom = 1;
  if (const LayoutView* const view = document.GetLayoutView()) {
    size = ViewportClientSize(*view);
    zoom = view->Style().EffectiveZoom();
  } else if (document.HasHadLayoutView() && document.IsInFrameWithoutBox()) {
    // In Blink, the layout view of a frame that loses its box stays.
    size = FrameScrolling::VisibleViewportSize(document);
    zoom = document.GetStyleEngine()->InitialZoom();
  } else {
    return std::nullopt;
  }
  return gfx::Size(AdjustForAbsoluteZoom::AdjustInt(size.width(), zoom),
                   AdjustForAbsoluteZoom::AdjustInt(size.height(), zoom));
}

// Element::OffsetParent(): the offset parent that sees into every shadow
// tree, from which HTMLElement's members add up offsets.
Element* OffsetParentOf(Element& element) {
  UpdateStyleAndLayoutForNode(element);
  const LayoutObject* const layout_object = element.GetLayoutObject();
  return layout_object ? OffsetParent(*layout_object, nullptr) : nullptr;
}

// HTMLElement::AdjustedOffsetForZoom().
int32_t AdjustedOffsetForZoom(const Element& element, LayoutUnit offset) {
  const LayoutObject* const layout_object = element.GetLayoutObject();
  DCHECK(layout_object);
  return AdjustForAbsoluteZoom::AdjustLayoutUnit(offset, layout_object->Style())
      .Round();
}

// HTMLElement::OffsetTopOrLeft().
int32_t OffsetTopOrLeft(HTMLElement& element, bool top) {
  UpdateStyleAndLayoutForNode(element);
  if (!GetLayoutBoxModelObject(element)) {
    return 0;
  }
  ReportIfKnownGapOfLayout(element, top ? "HTMLElement.prototype.offsetTop"
                                        : "HTMLElement.prototype.offsetLeft");

  TreeScopeRoots roots;
  const std::vector<const Node*> ancestor_tree_scopes =
      AncestorTreeScopes(element, roots);
  LayoutUnit offset;
  Element* offset_parent = &element;
  // This loop adds up all of the offsetTop/offsetLeft values for this and
  // parent shadow-hidden offsetParents up the flat tree. If
  // |ancestor_tree_scopes| doesn't contain the next |offset_parent|'s
  // TreeScope, then we know that |offset_parent| is shadow-hidden from |this|.
  do {
    // offset_parent->OffsetParent() may update style and layout:
    Element* next_offset_parent = OffsetParentOf(*offset_parent);
    if (const LayoutBoxModelObject* offset_parent_layout_object =
            GetLayoutBoxModelObject(*offset_parent)) {
      const PhysicalOffset offset_point =
          OffsetPoint(*offset_parent_layout_object, next_offset_parent);
      offset += top ? offset_point.top : offset_point.left;
    }
    offset_parent = next_offset_parent;
  } while (offset_parent && !std::ranges::contains(ancestor_tree_scopes,
                                                   &roots.Of(*offset_parent)));

  return AdjustedOffsetForZoom(element, offset);
}

}  // namespace

std::vector<gfx::QuadF> ClientQuads(const Element& element) {
  std::vector<gfx::QuadF> quads;
  const LayoutObject* const layout_object = element.GetLayoutObject();
  if (!layout_object) {
    return quads;
  }
  // A foreignObject goes as any other box.
  if (layout_object->IsSVGChild() && !layout_object->IsSVGForeignObject()) {
    // Get the bounding rectangle from the SVG model.
    const auto& svg_element = static_cast<const SVGElement&>(element);
    if (svg_element.IsSVGGraphicsElement() &&
        !static_cast<const SVGGraphicsElement&>(svg_element).IsNonRendered()) {
      quads.push_back(LocalToAbsoluteQuad(
          *layout_object, gfx::QuadF(layout_object->ObjectBoundingBox())));
    }
    return quads;
  }

  // FIXME: Handle table/inline-table with a caption.
  if (layout_object->IsBoxModelObject() || layout_object->IsBR()) {
    AbsoluteQuads(*layout_object, quads);
  }
  return quads;
}

void UpdateStyleAndLayoutForNode(const Node& node) {
  if (node.IsConnected()) {
    node.GetDocument().UpdateStyleAndLayoutForNode(node);
  }
}

void ReportKnownGapOfGeometry(std::string_view member) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (isolate && bindings::PerIsolateData::FeaturesOf(isolate)) {
    bindings::PerIsolateData::From(isolate)->ReportKnownGapOfBehaviour(member);
  }
}

void ReportIfKnownGapOfRects(const Element& element, std::string_view member) {
  if (const LayoutObject* const layout_object = element.GetLayoutObject();
      layout_object && (IsKnownGapOfLayout(*layout_object) ||
                        IsOnKnownGapOfMotionPath(*layout_object))) {
    ReportKnownGapOfGeometry(member);
    return;
  }
  // What an outermost svg holds has no part in its own rects.
  if (IsSVGElement(&element) &&
      !IsOutermostSVGSVGElement(static_cast<const SVGElement&>(element)) &&
      HasKnownGapOfSVGBounds(element)) {
    ReportKnownGapOfGeometry(member);
  }
}

gfx::Size ContentBoxSizeOfImageInput(const Element& element,
                                     std::string_view member) {
  UpdateStyleAndLayoutForNode(element);
  ReportIfKnownGapOfLayout(element, member);
  const LayoutBox* const box = GetLayoutBox(element);
  if (!box) {
    return gfx::Size();
  }
  const PhysicalSize size = PhysicalContentBoxRect(*box).size;
  return gfx::Size(
      AdjustForAbsoluteZoom::AdjustInt(size.width.ToInt(), box->Style()),
      AdjustForAbsoluteZoom::AdjustInt(size.height.ToInt(), box->Style()));
}

void ReportIfStandInLayout(const LayoutView& view, std::string_view member) {
  if (view.HasStandInLayout()) {
    ReportKnownGapOfGeometry(member);
  }
}

DOMRectList* Element::GetClientRects() {
  // Element::GetClientRectsNoAdjustment().
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfRects(*this, "Element.prototype.getClientRects");
  const std::vector<gfx::QuadF> quads = ClientQuads(*this);
  if (quads.empty()) {
    return bindings::MakeGarbageCollected<DOMRectList>();
  }
  const LayoutObject* const element_layout_object = GetLayoutObject();
  DCHECK(element_layout_object);
  std::vector<gfx::RectF> rects;
  rects.reserve(quads.size());
  for (const gfx::QuadF& quad : quads) {
    gfx::RectF rect = quad.BoundingBox();
    // Document::AdjustRectForScrollAndAbsoluteZoom().
    AdjustForAbsoluteZoom::AdjustRectMaybeExcludingCSSZoom(
        rect, *element_layout_object);
    rects.push_back(rect);
  }
  return bindings::MakeGarbageCollected<DOMRectList>(rects);
}

DOMRect* Element::GetBoundingClientRectForBinding() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfRects(*this, "Element.prototype.getBoundingClientRect");
  // Element::GetBoundingClientRectNoLifecycleUpdateNoAdjustment().
  gfx::RectF result;
  for (const gfx::QuadF& quad : ClientQuads(*this)) {
    result.Union(quad.BoundingBox());
  }
  // Element::GetBoundingClientRectNoLifecycleUpdate().
  if (result != gfx::RectF()) {
    const LayoutObject* const element_layout_object = GetLayoutObject();
    DCHECK(element_layout_object);
    AdjustForAbsoluteZoom::AdjustRectMaybeExcludingCSSZoom(
        result, *element_layout_object);
  }
  return DOMRect::FromRectF(result);
}

bool Element::CheckVisibility(const bindings::CheckVisibilityOptions& options) {
  // If we're checking content-visibility: auto, then we can just check if we're
  // display locked at all. This is because, content-visibility: hidden is
  // always checked, so regardless of _why_ we're locked, the answer will be
  // false if we're locked.
  if (options.content_visibility_auto &&
      DisplayLockDocumentState::IsInSkippedContents(*this)) {
    return false;
  }

  // If this element is offscreen and locked due to content-visibility:auto,
  // this method should not count that as invisible. That's checked above. What
  // an ancestor's hidden hides has no box, or shows nothing of it.
  GetDocument().UpdateStyleAndLayoutTreeForNodeInAuto(*this);

  if (!GetLayoutObject() || IsInOpenContentOfHidden(*this)) {
    return false;
  }

  const ComputedStyle* style = GetComputedStyle();
  if (!style) {
    return false;
  }

  if ((options.check_visibility_css || options.visibility_property) &&
      style->Visibility() != EVisibility::kVisible) {
    return false;
  }

  // Check for opacity:0 on the flat tree's inclusive ancestors. Each is
  // connected, as this element is, so its style is that of the document's last
  // update, which GetComputedStyle() would give after walking up to the root
  // to see that it is connected.
  if (options.check_opacity || options.opacity_property) {
    const StyleEngine* const engine = GetDocument().GetStyleEngine();
    DCHECK(engine);
    for (const Element* ancestor = this; ancestor;
         ancestor = ancestor->FlatTreeParentElement()) {
      if (const ComputedStyle* ancestor_style =
              ancestor->ComputedStyleOf(engine->Version());
          ancestor_style && !ancestor_style->IsEnsuredInDisplayNone() &&
          ancestor_style->Opacity() == 0.f) {
        return false;
      }
    }
  }

  return true;
}

int32_t Element::ScrollWidth() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.scrollWidth");

  if (GetDocument().ScrollingElementNoLayout() == this) {
    if (const LayoutView* view = GetDocument().GetLayoutView()) {
      return AdjustForAbsoluteZoom::AdjustInt(
          ScrollContainerContentsSize(*view).width(),
          AdjustForAbsoluteZoom::GetAbsoluteZoom(*view));
    }
    return 0;
  }

  if (const LayoutBox* box = GetLayoutBox(*this)) {
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(ScrollWidthOfBox(*box),
                                                   box->Style())
        .Round();
  }
  return 0;
}

int32_t Element::ScrollHeight() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.scrollHeight");

  if (GetDocument().ScrollingElementNoLayout() == this) {
    if (const LayoutView* view = GetDocument().GetLayoutView()) {
      return AdjustForAbsoluteZoom::AdjustInt(
          ScrollContainerContentsSize(*view).height(),
          AdjustForAbsoluteZoom::GetAbsoluteZoom(*view));
    }
    return 0;
  }

  if (const LayoutBox* box = GetLayoutBox(*this)) {
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(ScrollHeightOfBox(*box),
                                                   box->Style())
        .Round();
  }
  return 0;
}

int32_t Element::ClientTop() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.clientTop");
  // Element::ClientTopNoLayout().
  if (const LayoutBox* box = GetLayoutBox(*this)) {
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(
               PhysicalClientRect(*box).offset.top, box->Style())
        .Round();
  }
  return 0;
}

int32_t Element::ClientLeft() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.clientLeft");
  // Element::ClientLeftNoLayout().
  if (const LayoutBox* box = GetLayoutBox(*this)) {
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(
               PhysicalClientRect(*box).offset.left, box->Style())
        .Round();
  }
  return 0;
}

int32_t Element::ClientWidth() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.clientWidth");

  // When in strict mode, clientWidth for the document element should return the
  // width of the containing frame.
  // When in quirks mode, clientWidth for the body element should return the
  // width of the containing frame.
  if (IsViewportScrollElement(*this)) {
    if (const std::optional<gfx::Size> size =
            ClientSizeOfViewport(GetDocument())) {
      return size->width();
    }
  }

  if (const LayoutBox* box = GetLayoutBox(*this)) {
    // We don't have a table-wrapper box which is what clientWidth should be
    // using, just use the border-box size.
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(
               box->IsTable() ? box->StitchedSize().width
                              : PhysicalClientRect(*box).Width(),
               box->Style())
        .Round();
  }
  return 0;
}

int32_t Element::ClientHeight() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.clientHeight");

  // When in strict mode, clientHeight for the document element should return
  // the height of the containing frame.
  // When in quirks mode, clientHeight for the body element should return the
  // height of the containing frame.
  if (IsViewportScrollElement(*this)) {
    if (const std::optional<gfx::Size> size =
            ClientSizeOfViewport(GetDocument())) {
      return size->height();
    }
  }

  if (const LayoutBox* box = GetLayoutBox(*this)) {
    // We don't have a table-wrapper box which is what clientHeight should be
    // using, just use the border-box size.
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(
               box->IsTable() ? box->StitchedSize().height
                              : PhysicalClientRect(*box).Height(),
               box->Style())
        .Round();
  }
  return 0;
}

double Element::CurrentCSSZoom() {
  UpdateStyleAndLayoutTreeForNode(*this);
  if (const LayoutObject* layout_object = GetLayoutObject()) {
    return layout_object->Style().EffectiveZoom() /
           GetDocument().GetStyleEngine()->InitialZoom();
  }
  return 1.0;
}

Element* HTMLElement::UnclosedOffsetParent() {
  UpdateStyleAndLayoutForNode(*this);

  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return nullptr;
  }

  return OffsetParent(*layout_object, this);
}

int32_t HTMLElement::OffsetTopForBinding() {
  return OffsetTopOrLeft(*this, /*top=*/true);
}

int32_t HTMLElement::OffsetLeftForBinding() {
  return OffsetTopOrLeft(*this, /*top=*/false);
}

int32_t HTMLElement::OffsetWidthForBinding() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "HTMLElement.prototype.offsetWidth");
  int32_t result = 0;
  if (const LayoutBoxModelObject* layout_object =
          GetLayoutBoxModelObject(*this)) {
    result = AdjustedOffsetForZoom(*this, OffsetWidth(*layout_object));
  }
  return result;
}

int32_t HTMLElement::OffsetHeightForBinding() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "HTMLElement.prototype.offsetHeight");
  int32_t result = 0;
  if (const LayoutBoxModelObject* layout_object =
          GetLayoutBoxModelObject(*this)) {
    result = AdjustedOffsetForZoom(*this, OffsetHeight(*layout_object));
  }
  return result;
}

uint32_t HTMLImageElement::Width() {
  UpdateStyleAndLayoutForNode(*this);
  if (!GetLayoutObject()) {
    // Check the attribute first for an explicit pixel value.
    const std::u16string* const value = FindAttribute(u"width");
    if (const std::optional<uint32_t> width =
            value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt) {
      return *width;
    }
    // If the image is available, use its width.
    return image_loader_->DensityCorrectedNaturalSize(1).width();
  }

  ReportIfKnownGapOfLayout(*this, "HTMLImageElement.prototype.width");
  const LayoutBox* const box = GetLayoutBox(*this);
  return box ? AdjustForAbsoluteZoom::AdjustLayoutUnit(
                   PhysicalContentBoxRect(*box).Width(), box->Style())
                   .Round()
             : 0;
}

std::optional<float> HTMLImageElement::RenderedWidth() const {
  const LayoutBox* const box = GetLayoutBox(*this);
  if (!box) {
    return std::nullopt;
  }
  return AdjustForAbsoluteZoom::AdjustLayoutUnit(
             PhysicalContentBoxRect(*box).Width(), box->Style())
      .Round();
}

uint32_t HTMLImageElement::Height() {
  UpdateStyleAndLayoutForNode(*this);
  if (!GetLayoutObject()) {
    // Check the attribute first for an explicit pixel value.
    const std::u16string* const value = FindAttribute(u"height");
    if (const std::optional<uint32_t> height =
            value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt) {
      return *height;
    }
    // If the image is available, use its height.
    return image_loader_->DensityCorrectedNaturalSize(1).height();
  }

  ReportIfKnownGapOfLayout(*this, "HTMLImageElement.prototype.height");
  const LayoutBox* const box = GetLayoutBox(*this);
  return box ? AdjustForAbsoluteZoom::AdjustLayoutUnit(
                   PhysicalContentBoxRect(*box).Height(), box->Style())
                   .Round()
             : 0;
}

int32_t HTMLImageElement::X() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "HTMLImageElement.prototype.x");
  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return 0;
  }

  const PhysicalOffset abs_pos =
      LocalToAbsolutePoint(*layout_object, PhysicalOffset(),
                           {MapCoordinatesMode::kIgnoreTransforms});
  return abs_pos.left.ToInt();
}

int32_t HTMLImageElement::Y() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "HTMLImageElement.prototype.y");
  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return 0;
  }

  const PhysicalOffset abs_pos =
      LocalToAbsolutePoint(*layout_object, PhysicalOffset(),
                           {MapCoordinatesMode::kIgnoreTransforms});
  return abs_pos.top.ToInt();
}

}  // namespace mitto
