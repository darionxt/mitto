// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// DocumentOrShadowRoot's elementFromPoint() and elementsFromPoint(), as
// Blink's TreeScope gives them, and a document's caretPositionFromPoint() and
// caretRangeFromPoint(), as Blink's Document gives them: each brings the
// document's style and layout up to date, takes a point of the viewport in
// CSS pixels to the view's pixels, which the zoom of the Machine's display
// scales, hit tests the boxes of the view (layout/paint_layer.h) and gives
// each element hit, or the position there, as the tree sees it.
//
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc

#include "mitto/dom/element_from_point.h"

#include <algorithm>
#include <optional>
#include <string_view>

#include "base/check.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/caret_position.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/range.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// PointInFrameContentIfVisible(): whether `point_in_frame`, in CSS pixels, is
// in the viewport but for its scrollbars, which takes it to the view's pixels.
bool PointInFrameContentIfVisible(Document& document,
                                  gfx::PointF& point_in_frame) {
  // The standalone program's window shows its document without a frame.
  if (!document.IsCurrentDocumentOfItsWindow() ||
      document.DefaultView()->LostFrame()) {
    return false;
  }

  // The VisibleContentRect check below requires that scrollbars are up-to-date.
  document.UpdateStyleAndLayoutInAnyFrame();
  const StyleEngine* const style_engine = document.GetStyleEngine();
  if (!style_engine) {
    return false;
  }

  // The layout viewport's VisibleContentRect() without its scrollbars, and the
  // frame's zoom, the scale of the display. A frame whose element has no box
  // has no view here, and keeps the size that it had.
  const LayoutView* const view = document.GetLayoutView();
  const float layout_zoom_factor = style_engine->InitialZoom();
  gfx::Rect visible_frame_rect(
      view ? ViewportClientSize(*view)
           : ToFlooredSize(style_engine->InitialContainingBlockSize()));
  visible_frame_rect =
      gfx::ScaleToRoundedRect(visible_frame_rect, 1 / layout_zoom_factor);
  if (!visible_frame_rect.Contains(gfx::ToRoundedPoint(point_in_frame))) {
    return false;
  }

  point_in_frame.Scale(layout_zoom_factor);
  return true;
}

// The element whose pseudo-element `element` is, through those of
// pseudo-elements, as PseudoElement::UltimateOriginatingElement() gives it.
Element* UltimateOriginatingElement(Element* element) {
  while (element && element->GetPseudoId() != kPseudoIdNone) {
    element = static_cast<Element*>(element->BoxState().parent.Get());
  }
  return element;
}

// TreeScope::ElementForHitTest() for the web: the element of `node` as the
// tree whose root is `scope_root` sees it.
Element* ElementForHitTest(const Node& scope_root, Node* node) {
  if (!node || node->IsDocumentNode()) {
    return nullptr;
  }
  Element* element;
  if (node->IsElementNode() &&
      static_cast<Element*>(node)->GetPseudoId() != kPseudoIdNone) {
    element = UltimateOriginatingElement(static_cast<Element*>(node));
  } else if (node->IsTextNode()) {
    element = node->ParentOrShadowHostElement();
    // Element could be inside a nested pseudo.
    element = UltimateOriginatingElement(element);
  } else {
    element = static_cast<Element*>(node);
  }
  if (!element) {
    return nullptr;
  }
  return static_cast<Element*>(&EventPath::Retarget(scope_root, *element));
}

bool ShouldAcceptNonElementNode(const Node& node) {
  const Node* const parent = node.ParentNode();
  if (!parent) {
    return false;
  }
  // In some cases the hit test doesn't return slot elements, so we can only
  // get it through its child and can't skip it.
  if (parent->IsElementNode() &&
      static_cast<const Element*>(parent)->HasHTMLTagName(u"slot")) {
    return true;
  }
  // SVG text content elements has no background, and are thus not
  // hit during the background phase of hit-testing. Because of that
  // we need to allow any child (Text) node of these elements.
  return IsSVGElement(parent) &&
         static_cast<const SVGElement*>(parent)->IsSVGTextContentElement();
}

// TreeScope::ElementFromPoint().
Element* ElementFromPointIn(const Node& scope_root,
                            double x,
                            double y,
                            std::string_view member) {
  const std::optional<HitTestResult> result =
      HitTestInDocument(scope_root.GetDocument(), x, y, member,
                        HitTestRequest::kReadOnly | HitTestRequest::kActive);
  return result ? ElementForHitTest(scope_root, result->InnerNode()) : nullptr;
}

// TreeScope::ElementsFromPoint().
HeapValueVector<cppgc::Member<Element>> ElementsFromPointIn(
    const Node& scope_root,
    double x,
    double y,
    std::string_view member) {
  const std::optional<HitTestResult> result = HitTestInDocument(
      scope_root.GetDocument(), x, y, member,
      HitTestRequest::kReadOnly | HitTestRequest::kActive |
          HitTestRequest::kListBased | HitTestRequest::kPenetratingList);
  return result ? ElementsFromHitTestResult(scope_root, *result)
                : HeapValueVector<cppgc::Member<Element>>();
}

// Document::PositionAdjustedToTreeScope(): `position`, or before the host in
// the tree whose root is `scope_root` of the shadow tree that holds it.
Position PositionAdjustedToTreeScope(const Node& scope_root,
                                     const Position& position) {
  DCHECK(position.IsNotNull());
  // Note: Since |Position::ComputeContainerNode()| returns |nullptr| if
  // |position| is |BeforeAnchor| or |AfterAnchor|.
  Node* const anchor_node = position.AnchorNode();
  if (&TreeScopeOf(*anchor_node) == &scope_root) {
    return position;
  }
  Node* const shadow_host = AncestorInTreeScope(scope_root, anchor_node);
  return Position::BeforeNode(*shadow_host);
}

// Document::CreateRangeAdjustedToTreeScope(): a range collapsed at
// `position`, as the tree whose root is `scope_root` sees it, whose boundary
// points no check of a Range refuses.
Range* CreateRangeAdjustedToTreeScope(const Node& scope_root,
                                      const Position& position) {
  const Position adjusted_position =
      PositionAdjustedToTreeScope(scope_root, position);
  Node* const container = adjusted_position.ComputeContainerNode();
  const uint32_t offset = adjusted_position.ComputeOffsetInContainerNode();
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Range* const range = Range::Create(scope_root.GetDocument());
  range->SetStart(container, offset, exception_state);
  range->SetEnd(container, offset, exception_state);
  return range;
}

// Document::CreateCaretPosition().
CaretPosition* CreateCaretPosition(const Position& position) {
  return bindings::MakeGarbageCollected<CaretPosition>(
      position.AnchorNode(), position.ComputeOffsetInContainerNode());
}

}  // namespace

HeapValueVector<cppgc::Member<Element>> ElementsFromHitTestResult(
    const Node& scope_root,
    const HitTestResult& result) {
  HeapValueVector<cppgc::Member<Element>> elements;
  Node* last_node = nullptr;
  for (Node* node : result.ListBasedTestResult()) {
    if (!node->IsElementNode() && !ShouldAcceptNonElementNode(*node)) {
      continue;
    }
    node = ElementForHitTest(scope_root, node);
    // Prune duplicate entries. A pseudo ::before content above its parent
    // node should only result in a single entry.
    if (node == last_node) {
      continue;
    }
    if (node) {
      elements.push_back(static_cast<Element*>(node));
      last_node = node;
    }
  }
  if (Element* document_element = scope_root.GetDocument().DocumentElement()) {
    if (elements.empty() || elements.back().Get() != document_element) {
      elements.push_back(document_element);
    }
  }
  return elements;
}

// HitTestInDocumentImpl(), with LayoutView::HitTest(): what is at the point,
// in CSS pixels of the viewport, or nothing for a point outside of it.
std::optional<HitTestResult> HitTestInDocument(
    Document& document,
    double x,
    double y,
    std::string_view member,
    HitTestRequest::HitTestRequestType request_type) {
  gfx::PointF hit_point(x, y);
  if (!PointInFrameContentIfVisible(document, hit_point)) {
    return std::nullopt;
  }

  const HitTestLocation location(hit_point);
  HitTestResult result(HitTestRequest(request_type), location);
  // LayoutView::HitTest() hits nothing in a frame whose element has no box, as
  // nothing prepares the paint of its view.
  if (const LayoutView* const view = document.GetLayoutView()) {
    ReportIfStandInLayout(*view, member);
    HitTestView(*view, location, result);
  }
  return result;
}

Element* Document::ElementFromPoint(double x, double y) {
  return ElementFromPointIn(*this, x, y, "Document.prototype.elementFromPoint");
}

HeapValueVector<cppgc::Member<Element>> Document::ElementsFromPoint(double x,
                                                                    double y) {
  return ElementsFromPointIn(*this, x, y,
                             "Document.prototype.elementsFromPoint");
}

Element* ShadowRoot::ElementFromPoint(double x, double y) {
  return ElementFromPointIn(*this, x, y,
                            "ShadowRoot.prototype.elementFromPoint");
}

HeapValueVector<cppgc::Member<Element>> ShadowRoot::ElementsFromPoint(
    double x,
    double y) {
  return ElementsFromPointIn(*this, x, y,
                             "ShadowRoot.prototype.elementsFromPoint");
}

namespace {

// Where a hit puts the caret. The controls of an audio or a video element are
// a shadow tree in Blink, which a Page does not make and which covers the
// element, so what hits the element hits that tree, whose positions a script
// sees as the one before the element.
PositionWithAffinity CaretOfHit(const HitTestResult& result) {
  const Node* const node = result.InnerNode();
  if (node && node->IsElementNode()) {
    const Element& element = static_cast<const Element&>(*node);
    if ((element.HasHTMLTagName(u"audio") ||
         element.HasHTMLTagName(u"video")) &&
        element.FindAttribute(u"controls")) {
      return PositionWithAffinity(Position::InParentBeforeNode(element));
    }
  }
  return result.GetPosition();
}

}  // namespace

Range* Document::CaretRangeFromPoint(int32_t x, int32_t y) {
  const std::optional<HitTestResult> result =
      HitTestInDocument(*this, x, y, "Document.prototype.caretRangeFromPoint");
  if (!result) {
    return nullptr;
  }
  const PositionWithAffinity position_with_affinity = CaretOfHit(*result);
  if (position_with_affinity.IsNull()) {
    return nullptr;
  }

  const Position range_compliant_position =
      position_with_affinity.GetPosition().ParentAnchoredEquivalent();
  return CreateRangeAdjustedToTreeScope(*this, range_compliant_position);
}

CaretPosition* Document::CaretPositionFromPoint(
    float x,
    float y,
    const bindings::CaretPositionFromPointOptions& options) {
  const std::optional<HitTestResult> result = HitTestInDocument(
      *this, x, y, "Document.prototype.caretPositionFromPoint");
  if (!result) {
    return nullptr;
  }
  const PositionWithAffinity position_with_affinity = CaretOfHit(*result);
  if (position_with_affinity.IsNull()) {
    return nullptr;
  }

  Node* anchor_node = position_with_affinity.AnchorNode();
  // CaretPosition gives the control for a position in its tree. That is not
  // always in the inner editor: the way down from a block around the control
  // can end in the placeholder, which counts as the start of the value.
  if (TextControlElement* const text_control =
          EnclosingTextControl(anchor_node)) {
    anchor_node = text_control;
  }
  bool adjust_position = false;
  while (anchor_node->IsInShadowTree() &&
         !std::ranges::contains(options.shadow_roots,
                                anchor_node->ContainingShadowRoot())) {
    anchor_node = anchor_node->OwnerShadowHost();
    adjust_position = true;
  }
  const Position adjusted_position =
      adjust_position ? Position::InParentBeforeNode(*anchor_node)
                      : position_with_affinity.GetPosition();
  CHECK(!adjusted_position.IsNull());

  return CreateCaretPosition(adjusted_position.ParentAnchoredEquivalent());
}

}  // namespace mitto
