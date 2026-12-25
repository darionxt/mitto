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
// CSSOM View's members of Element, HTMLElement and HTMLImageElement that read
// the geometry of boxes, as Blink's give them: each brings the document's
// style and layout up to date first, maps the box through
// layout/map_coordinates.h, and divides by the zoom, which holds the scale of
// the Machine's display, so that a page reads what Chrome would give at that
// scale.
//
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_image_element.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollable_area.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.h

#include <algorithm>
#include <string_view>
#include <vector>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/used_lengths.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Document::UpdateStyleAndLayoutForNode(): brings the styles and the layout up
// to date for a read of `node`, which a node outside the document skips, as it
// has no box to read.
void UpdateStyleAndLayoutForNode(const Node& node) {
  if (node.IsConnected()) {
    node.GetDocument().UpdateStyleAndLayout();
  }
}

// Document::UpdateStyleAndLayoutTreeForElement(): the same for the styles and
// the boxes alone. Blink's brings the boxes up to date too, where the
// Document's of that name updates the element's style alone.
void UpdateStyleAndLayoutTreeForNode(const Node& node) {
  if (node.IsConnected()) {
    node.GetDocument().UpdateStyleAndLayoutTree();
  }
}

// Whether the place of `layout_object` goes by an inline box in a way that
// layout does not follow yet: its position, or that of a box around it, is
// computed against one, or it is in a sticky one, which does not move.
bool IsPlacedByInlineBox(const LayoutObject& layout_object) {
  if (GoesByInlineContainer(layout_object)) {
    return true;
  }
  for (const LayoutObject* object = &layout_object; object;
       object = object->Parent()) {
    if (object->IsStickyPositioned() && !object->IsBox()) {
      return true;
    }
  }
  return false;
}

// Whether the geometry that layout gives `layout_object` may not be Chrome's:
// once a box of the document is laid out by what only stands in for its kind
// of layout, as a grid is; for a box that an inline box places; and for an
// inline box or text, which have no rects yet.
bool IsKnownGapOfLayout(const LayoutObject& layout_object) {
  return layout_object.View()->HasStandInLayout() || !layout_object.IsBox() ||
         IsPlacedByInlineBox(layout_object);
}

// Reports `member` as a Known Gap, as getComputedStyle() reports a length
// that it reads off a box that is not Chrome's. A test's isolate, which has no
// Page's data, hears of nothing.
void ReportKnownGap(std::string_view member) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (isolate && bindings::PerIsolateData::FeaturesOf(isolate)) {
    bindings::PerIsolateData::From(isolate)->ReportKnownGapOfBehaviour(member);
  }
}

// The same when what `member` reads off the box of `element` may not be
// Chrome's.
void ReportIfKnownGapOfLayout(const Element& element, std::string_view member) {
  if (const LayoutObject* const layout_object = element.GetLayoutObject();
      layout_object && IsKnownGapOfLayout(*layout_object)) {
    ReportKnownGap(member);
  }
}

// Whether a transform moves `layout_object` or a box that it is in, which the
// mappings do not apply yet: that of transform, translate, rotate, scale or a
// motion path, as ComputedStyle::HasTransform() has them, on a box, as
// LayoutObject::HasTransform() takes them, which an inline box ignores. An
// animation changes no style yet, so it moves nothing here either.
bool IsInTransformedBox(const LayoutObject& layout_object) {
  for (const LayoutObject* object = &layout_object;
       object && !object->IsLayoutView(); object = object->Parent()) {
    if (!object->IsBox()) {
      continue;
    }
    const ComputedStyle& style = object->Style();
    if (!style.Transform().empty() || style.Translate() || style.Rotate() ||
        style.Scale() || style.OffsetPath() ||
        (!style.OffsetPosition().X().IsAuto() &&
         !style.OffsetPosition().X().IsNone())) {
      return true;
    }
  }
  return false;
}

// The same for the rects of `element` in the viewport, which a transform on
// the way moves too.
void ReportIfKnownGapOfRects(const Element& element, std::string_view member) {
  if (const LayoutObject* const layout_object = element.GetLayoutObject();
      layout_object && (IsKnownGapOfLayout(*layout_object) ||
                        IsInTransformedBox(*layout_object))) {
    ReportKnownGap(member);
  }
}

const LayoutBox* GetLayoutBox(const Element& element) {
  return DynamicTo<LayoutBox>(element.GetLayoutObject());
}

const LayoutBoxModelObject* GetLayoutBoxModelObject(const Element& element) {
  return DynamicTo<LayoutBoxModelObject>(element.GetLayoutObject());
}

// LayoutObject::IsTextField(): the box of an input whose type is a text
// field, which is Blink's LayoutTextControlSingleLine.
bool IsTextField(const LayoutBox& box) {
  const Element* const element = box.GetElement();
  return element && element->HasHTMLTagName(u"input") &&
         static_cast<const HTMLInputElement*>(element)
             ->GetInputType()
             .IsTextFieldInputType();
}

// Element::PhysicalClientRect(): the padding box, and of a text field the
// content box in the inline axis, as text fields clip their text there.
PhysicalRect PhysicalClientRect(const LayoutBox& box) {
  PhysicalRect rect = box.PhysicalPaddingBoxRect();
  if (!IsTextField(box)) {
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
// scroll size, with what the field's client rect has around it. A Page builds
// no inner editor, so a text field's is its client rect's, which Blink's is
// while the value fits.
// A text field with a value reports `member`, as the value may not fit.
void ReportIfTextFieldWithValue(const LayoutBox& box, std::string_view member) {
  if (IsTextField(box) && static_cast<const HTMLInputElement*>(box.GetElement())
                                  ->InnerEditorValueLength() != 0) {
    ReportKnownGap(member);
  }
}
LayoutUnit ScrollWidthOfBox(const LayoutBox& box) {
  return IsTextField(box) ? PhysicalClientRect(box).Width()
                          : mitto::ScrollWidth(box);
}
LayoutUnit ScrollHeightOfBox(const LayoutBox& box) {
  return IsTextField(box) ? PhysicalClientRect(box).Height()
                          : mitto::ScrollHeight(box);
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

// Document::ScrollingElementNoLayout(): in quirks mode the body, unless its
// box scrolls itself, and else the document element.
const Element* ScrollingElementNoLayout(const Document& document) {
  if (document.InQuirksMode()) {
    const Element* const body = document.FirstBodyElement();
    if (!body) {
      return nullptr;
    }
    const LayoutObject* const box = body->GetLayoutObject();
    return box && box->IsScrollContainer() ? nullptr : body;
  }
  return document.DocumentElement();
}

// The client size of the viewport: LayoutView::GetLayoutSize() without the
// scrollbars that the view shows, as ScrollableArea::ExcludeScrollbars() takes
// them off. The room that `scrollbar-gutter` keeps for one, which the view's
// padding box leaves out, counts.
gfx::Size ViewportClientSize(const LayoutView& view) {
  gfx::Size size = ToFlooredSize(view.InitialContainingBlockSize());
  if (const Scrollbars* const scrollbars = view.GetScrollbars()) {
    size.set_width(std::max(0, size.width() - scrollbars->VerticalWidth(view)));
    size.set_height(
        std::max(0, size.height() - scrollbars->HorizontalHeight(view)));
  }
  return size;
}

// Element::ClientQuads(). An element of SVG has no box of its own yet, but
// for the outermost svg, whose box is an ordinary one.
std::vector<gfx::QuadF> ClientQuads(const Element& element) {
  std::vector<gfx::QuadF> quads;
  const LayoutObject* const layout_object = element.GetLayoutObject();
  if (!layout_object) {
    return quads;
  }
  // FIXME: Handle table/inline-table with a caption.
  if (layout_object->IsBoxModelObject() || layout_object->IsBR()) {
    AbsoluteQuads(*layout_object, quads);
  }
  return quads;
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
  // An offset from an inline offsetParent counts from its containing block,
  // as inline boxes have no rects yet.
  bool is_known_gap = IsKnownGapOfLayout(*element.GetLayoutObject());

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
    if (next_offset_parent && next_offset_parent->GetLayoutObject() &&
        !next_offset_parent->GetLayoutObject()->IsBox()) {
      is_known_gap = true;
    }
    if (const LayoutBoxModelObject* offset_parent_layout_object =
            GetLayoutBoxModelObject(*offset_parent)) {
      const PhysicalOffset offset_point =
          OffsetPoint(*offset_parent_layout_object, next_offset_parent);
      offset += top ? offset_point.top : offset_point.left;
    }
    offset_parent = next_offset_parent;
  } while (offset_parent && !std::ranges::contains(ancestor_tree_scopes,
                                                   &roots.Of(*offset_parent)));

  if (is_known_gap) {
    ReportKnownGap(top ? "HTMLElement.prototype.offsetTop"
                       : "HTMLElement.prototype.offsetLeft");
  }
  return AdjustedOffsetForZoom(element, offset);
}

}  // namespace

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
  // content-visibility: auto locks nothing here, as it is as visible, so the
  // option asks for nothing more, and what an ancestor's hidden hides has no
  // box.
  UpdateStyleAndLayoutTreeForNode(*this);

  if (!GetLayoutObject()) {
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

  if (ScrollingElementNoLayout(GetDocument()) == this) {
    if (const LayoutView* view = GetDocument().GetLayoutView()) {
      return AdjustForAbsoluteZoom::AdjustInt(
          ScrollContainerContentsSize(*view).width(),
          AdjustForAbsoluteZoom::GetAbsoluteZoom(*view));
    }
    return 0;
  }

  if (const LayoutBox* box = GetLayoutBox(*this)) {
    ReportIfTextFieldWithValue(*box, "Element.prototype.scrollWidth");
    return AdjustForAbsoluteZoom::AdjustLayoutUnit(ScrollWidthOfBox(*box),
                                                   box->Style())
        .Round();
  }
  return 0;
}

int32_t Element::ScrollHeight() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfLayout(*this, "Element.prototype.scrollHeight");

  if (ScrollingElementNoLayout(GetDocument()) == this) {
    if (const LayoutView* view = GetDocument().GetLayoutView()) {
      return AdjustForAbsoluteZoom::AdjustInt(
          ScrollContainerContentsSize(*view).height(),
          AdjustForAbsoluteZoom::GetAbsoluteZoom(*view));
    }
    return 0;
  }

  if (const LayoutBox* box = GetLayoutBox(*this)) {
    ReportIfTextFieldWithValue(*box, "Element.prototype.scrollHeight");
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
    if (const LayoutView* view = GetDocument().GetLayoutView()) {
      return AdjustForAbsoluteZoom::AdjustInt(ViewportClientSize(*view).width(),
                                              view->Style());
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
    if (const LayoutView* view = GetDocument().GetLayoutView()) {
      return AdjustForAbsoluteZoom::AdjustInt(
          ViewportClientSize(*view).height(), view->Style());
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
