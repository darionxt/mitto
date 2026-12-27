// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Rob Buis <buis@kde.org>
// Copyright (C) 2014 Samsung Electronics. All rights reserved.
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2014 Google, Inc.
// Copyright (C) 2010 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2004, 2005, 2006 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2010 Rob Buis <rwlbuis@gmail.com>
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2010 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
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
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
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
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What layout asks of the elements of SVG, and what a page asks of their
// layout: the outlines of shapes, the transform of a viewBox, the transforms of
// coordinates, and the marks that a changed attribute leaves on the boxes.
//
// Upstream: third_party/blink/renderer/core/svg/svg_circle_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_ellipse_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_fit_to_view_box.cc
// Upstream: third_party/blink/renderer/core/svg/svg_geometry_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_graphics_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_line_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_marker_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_path_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_poly_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_preserve_aspect_ratio.cc
// Upstream: third_party/blink/renderer/core/svg/svg_rect_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_svg_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_tests.cc
// Upstream: third_party/blink/renderer/core/svg/svg_text_path_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_tspan_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_viewport_container_element.cc

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/svg_path.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/navigator.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/svg_length.h"
#include "mitto/dom/svg_lists.h"
#include "mitto/dom/svg_transforms.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/geometry/stroke_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/layout_svg_shape.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/layout_svg_viewport_container.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/style/basic_shape_path.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/svg_path_builder.h"
#include "mitto/style/svg_path_query.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace traversal = layout_tree_builder_traversal;

namespace {

// The interface's constants of preserveAspectRatio.
enum Align : uint16_t {
  kNone = 1,
  kXMinYMin = 2,
  kXMidYMin = 3,
  kXMaxYMin = 4,
  kXMinYMid = 5,
  kXMidYMid = 6,
  kXMaxYMid = 7,
  kXMinYMax = 8,
  kXMidYMax = 9,
  kXMaxYMax = 10,
};
enum MeetOrSlice : uint16_t {
  kMeet = 1,
  kSlice = 2,
};

// SVGPreserveAspectRatio::ComputeTransform().
AffineTransform ComputeViewBoxTransform(
    const SVGPreserveAspectRatioValue& preserve_aspect_ratio,
    const gfx::RectF& view_box,
    const gfx::SizeF& viewport_size) {
  DCHECK(!view_box.IsEmpty());
  DCHECK(!viewport_size.IsEmpty());
  const uint16_t align = preserve_aspect_ratio.align;
  const uint16_t meet_or_slice = preserve_aspect_ratio.meet_or_slice;

  const double logical_x = view_box.x();
  const double logical_y = view_box.y();
  const double logical_width = view_box.width();
  const double logical_height = view_box.height();
  const double physical_width = viewport_size.width();
  const double physical_height = viewport_size.height();

  AffineTransform transform;
  if (align == kNone) {
    transform.Scale(physical_width / logical_width,
                    physical_height / logical_height);
    transform.Translate(-logical_x, -logical_y);
    return transform;
  }

  const double logical_ratio = logical_width / logical_height;
  const double physical_ratio = physical_width / physical_height;
  if ((logical_ratio < physical_ratio && meet_or_slice == kMeet) ||
      (logical_ratio >= physical_ratio && meet_or_slice == kSlice)) {
    transform.Scale(physical_height / logical_height,
                    physical_height / logical_height);

    if (align == kXMinYMin || align == kXMinYMid || align == kXMinYMax) {
      transform.Translate(-logical_x, -logical_y);
    } else if (align == kXMidYMin || align == kXMidYMid || align == kXMidYMax) {
      transform.Translate(
          -logical_x - (logical_width -
                        physical_width * logical_height / physical_height) /
                           2,
          -logical_y);
    } else {
      transform.Translate(
          -logical_x - (logical_width -
                        physical_width * logical_height / physical_height),
          -logical_y);
    }
    return transform;
  }

  transform.Scale(physical_width / logical_width,
                  physical_width / logical_width);

  if (align == kXMinYMin || align == kXMidYMin || align == kXMaxYMin) {
    transform.Translate(-logical_x, -logical_y);
  } else if (align == kXMinYMid || align == kXMidYMid || align == kXMaxYMid) {
    transform.Translate(
        -logical_x,
        -logical_y - (logical_height -
                      physical_height * logical_width / physical_width) /
                         2);
  } else {
    transform.Translate(
        -logical_x,
        -logical_y - (logical_height -
                      physical_height * logical_width / physical_width));
  }
  return transform;
}

bool IsLangTagPrefix(std::u16string_view lang_tag,
                     std::u16string_view language) {
  return base::StartsWith(lang_tag, language,
                          base::CompareCase::INSENSITIVE_ASCII) &&
         (lang_tag.size() == language.size() ||
          lang_tag[language.size()] == u'-');
}

bool MatchesLanguageList(std::u16string_view lang_tag,
                         const std::vector<std::u16string>& languages) {
  return std::ranges::any_of(languages,
                             [lang_tag](const std::u16string& language) {
                               return IsLangTagPrefix(lang_tag, language);
                             });
}

// Blink's IsViewportElement(): one that ends the way up of getCTM().
bool IsViewportElement(const Element& element) {
  return IsSVGElementNamed(&element, u"svg") ||
         IsSVGElementNamed(&element, u"symbol") ||
         IsSVGElementNamed(&element, u"foreignObject") ||
         IsSVGElementNamed(&element, u"image");
}

// MarkForLayoutAndParentResourceInvalidation(), without the clip paths, masks
// and other resources around the box, as nothing paints them.
void MarkForLayout(LayoutObject& layout_object) {
  layout_object.SetNeedsLayout();
}

// SVGElement::CalculateTransform(), without the motion of <animateMotion>,
// which a Page does not run.
AffineTransform CalculateTransform(const SVGElement& element) {
  const LayoutObject* const layout_object = element.GetLayoutObject();
  if (!layout_object || !layout_object->Style().HasTransform()) {
    return AffineTransform();
  }
  return transform_helper::ComputeTransform(
      *layout_object, transform_helper::ComputeReferenceBox(*layout_object));
}

// Whether `node` is an element that has a box with a transform in Chrome and
// none here yet.
bool LacksTransformedBox(const Node* node) {
  return IsSVGElementNamed(node, u"foreignObject") ||
         IsSVGElementNamed(node, u"image") || IsSVGElementNamed(node, u"use");
}

// Whether `node` is an element that has a box in Chrome and none here yet.
// SVGTextPathElement::LayoutObjectIsNeeded() goes by the parent.
bool LacksBox(const Node* node) {
  if (IsSVGElementNamed(node, u"textPath")) {
    const Node* const parent = node->ParentNode();
    return IsSVGElementNamed(parent, u"a") ||
           IsSVGElementNamed(parent, u"text");
  }
  return LacksTransformedBox(node);
}

// Whether `element` can be a part of a <textPath>, whose box in Chrome is in
// that of the <textPath>.
bool IsForTextPath(const Element& element) {
  const std::u16string_view name = element.LocalName();
  return name == u"tspan" || name == u"a";
}

// Reports `member` where the transform of an element without its box is missing
// from the CTM of `element`.
void ReportIfKnownGapOfCTM(const Element& element, std::string_view member) {
  for (const Element* current = &element; IsSVGElement(current);
       current = current->ParentOrShadowHostElement()) {
    if (LacksTransformedBox(current)) {
      ReportKnownGapOfGeometry(member);
      return;
    }
  }
}

// The viewBox of an element that includes SVGFitToViewBox, or an empty rect for
// one without an area, and its transform to a viewport.
gfx::RectF ViewBoxOf(SVGElement& element) {
  const SVGRectValue& value = element.ViewBox()->BaseValue();
  const gfx::RectF view_box(value.x, value.y, value.width, value.height);
  return view_box.IsEmpty() ? gfx::RectF() : view_box;
}

AffineTransform ViewBoxTransformOf(SVGElement& element,
                                   const gfx::SizeF& viewport_size) {
  const gfx::RectF view_box = ViewBoxOf(element);
  if (view_box.IsEmpty() || viewport_size.IsEmpty()) {
    return AffineTransform();
  }
  return ComputeViewBoxTransform(element.PreserveAspectRatio()->BaseValue(),
                                 view_box, viewport_size);
}

// Blink's AsPathFromPoints(). `builder` is empty.
void AddPoints(SVGAnimatedPointList& points, PathBuilder& builder) {
  const auto& items = points.Items();
  for (size_t i = 0; i < items.size(); ++i) {
    const std::array<float, 2>& value = items[i]->value;
    const gfx::PointF point(value[0], value[1]);
    if (i == 0) {
      builder.MoveTo(point);
    } else {
      builder.LineTo(point);
    }
  }
}

}  // namespace

bool HoldsSVGElementWithoutBox(const Element& element) {
  for (const Node* node = &element; node; node = node->NextInTree(&element)) {
    if (LacksBox(node)) {
      return true;
    }
  }
  return false;
}

bool HasKnownGapOfSVGBounds(const Element& element) {
  if (HoldsSVGElementWithoutBox(element)) {
    return true;
  }
  const LayoutObject* const box = element.GetLayoutObject();
  if (const LayoutSVGText* const text =
          LayoutSVGText::LocateLayoutSVGTextAncestor(box)) {
    return text->LacksInkBounds();
  }
  for (const LayoutObject* object = box; object;
       object = object->NextInPreOrder(box)) {
    if (const auto* const text = DynamicTo<LayoutSVGText>(object);
        text && text->LacksInkBounds()) {
      return true;
    }
  }
  return false;
}

const LayoutObject* BoxAroundElementWithoutBox(SVGElement& element) {
  for (Node* node = &element; IsSVGElement(node); node = node->ParentNode()) {
    auto& current = static_cast<SVGElement&>(*node);
    const ComputedStyle* const style = current.BoxStyle();
    if (current.GetLayoutObject() || !style ||
        style->Display() == EDisplay::kNone || !current.IsValid()) {
      return nullptr;
    }
    // An element of `display: contents` has no box in Chrome either, but what
    // is in it has one, in the box around it.
    if (node == &element && style->Display() == EDisplay::kContents) {
      return nullptr;
    }
    if (LacksBox(node)) {
      const Node* const parent = traversal::LayoutParent(*node);
      return IsSVGElement(parent) ? parent->GetLayoutObject() : nullptr;
    }
    if (!IsForTextPath(current)) {
      return nullptr;
    }
  }
  return nullptr;
}

// SVGElement.

bool SVGElement::IsValid() {
  return true;
}

bool SVGElement::SelfHasRelativeLengths() {
  return false;
}

bool SVGElement::IsSVGGraphicsElement() const {
  return false;
}

bool SVGElement::IsSVGTextContentElement() const {
  return false;
}

AffineTransform SVGElement::LocalCoordinateSpaceTransform(CTMScope scope) {
  return AffineTransform();
}

bool SVGElement::AreTestsValid() {
  if (FindAttribute(u"systemLanguage")) {
    // A document whose elements ask for styles has a window.
    const std::vector<std::u16string>& languages =
        GetDocument().DefaultView()->Navigator()->LanguageList();
    if (std::ranges::none_of(SystemLanguage()->Values(),
                             [&languages](const std::u16string& lang_tag) {
                               return MatchesLanguageList(lang_tag, languages);
                             })) {
      return false;
    }
  }

  if (FindAttribute(u"requiredExtensions")) {
    const std::vector<std::u16string>& extensions =
        RequiredExtensions()->Values();
    // 'If a null string or empty string value is given to attribute
    // 'requiredExtensions', the attribute evaluates to "false".'
    if (extensions.empty()) {
      return false;
    }
    for (const std::u16string& extension : extensions) {
      if (extension != html_names::kXhtmlNamespace &&
          extension != html_names::kMathMlNamespace) {
        return false;
      }
    }
  }
  return true;
}

bool SVGMaskElement::IsValid() {
  return AreTestsValid();
}

bool SVGPatternElement::IsValid() {
  return AreTestsValid();
}

AffineTransform SVGClipPathElement::LocalCoordinateSpaceTransform(
    CTMScope scope) {
  return CalculateTransform(*this);
}

// SVGMarkerElement.

AffineTransform SVGMarkerElement::ViewBoxToViewTransform(
    const gfx::SizeF& viewport_size) {
  return ViewBoxTransformOf(*this, viewport_size);
}

// SVGGraphicsElement.

bool SVGGraphicsElement::IsValid() {
  return AreTestsValid();
}

bool SVGGraphicsElement::IsSVGGraphicsElement() const {
  return true;
}

bool SVGGraphicsElement::IsNonRendered() const {
  for (const LayoutObject* object = GetLayoutObject(); object;
       object = object->Parent()) {
    if (object->IsSVGHiddenContainer()) {
      return true;
    }
    if (object->IsSVGRoot()) {
      break;
    }
  }
  return false;
}

AffineTransform SVGGraphicsElement::LocalCoordinateSpaceTransform(
    CTMScope scope) {
  return CalculateTransform(*this);
}

AffineTransform SVGGraphicsElement::ComputeCTM(
    CTMScope scope,
    const SVGGraphicsElement* ancestor) {
  AffineTransform ctm;
  for (Element* current = this; IsSVGElement(current);
       current = current->ParentOrShadowHostElement()) {
    ctm = static_cast<SVGElement*>(current)
              ->LocalCoordinateSpaceTransform(scope)
              .PreConcat(ctm);
    // Stop at the nearest viewport ancestor.
    if (scope == CTMScope::kNearestViewport && current != this &&
        IsViewportElement(*current)) {
      break;
    }
    // Stop at the designated ancestor.
    if (scope == CTMScope::kAncestor && current == ancestor) {
      break;
    }
  }
  return ctm;
}

SVGMatrix* SVGGraphicsElement::GetCTM() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfCTM(*this, "SVGGraphicsElement.prototype.getCTM");
  return SVGMatrix::Create(ComputeCTM(CTMScope::kNearestViewport));
}

SVGMatrix* SVGGraphicsElement::GetScreenCTM() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfCTM(*this, "SVGGraphicsElement.prototype.getScreenCTM");
  return SVGMatrix::Create(ComputeCTM(CTMScope::kScreen));
}

SVGElement* SVGGraphicsElement::NearestViewportElement() const {
  for (Element* current = ParentOrShadowHostElement(); current;
       current = current->ParentOrShadowHostElement()) {
    if (IsViewportElement(*current)) {
      return static_cast<SVGElement*>(current);
    }
  }
  return nullptr;
}

SVGElement* SVGGraphicsElement::FarthestViewportElement() const {
  SVGElement* farthest = nullptr;
  for (Element* current = ParentOrShadowHostElement(); current;
       current = current->ParentOrShadowHostElement()) {
    if (IsViewportElement(*current)) {
      farthest = static_cast<SVGElement*>(current);
    }
  }
  return farthest;
}

SVGRect* SVGGraphicsElement::GetBBoxFromJavascript() {
  UpdateStyleAndLayoutForNode(*this);
  if (IsConnected() && HasKnownGapOfSVGBounds(*this)) {
    ReportKnownGapOfGeometry("SVGGraphicsElement.prototype.getBBox");
  }
  const LayoutObject* const layout_object = GetLayoutObject();
  return SVGRect::CreateDetached(
      layout_object ? layout_object->ObjectBoundingBox() : gfx::RectF());
}

void SVGGraphicsElement::SvgAttributeChanged(const QualifiedName& name) {
  // Reattach so the IsValid() check will be run again as the boxes are made.
  // As in Node::SetForceReattachLayoutTree(), one without a style is passed
  // over. SetNeedsNewBoxes() would give it one, as it renews every style.
  if (!name.namespace_uri && (name.local_name == u"requiredExtensions" ||
                              name.local_name == u"systemLanguage")) {
    if (BoxStyle()) {
      BoxState().needs_reattach = true;
    }
    return;
  }
  SVGElement::SvgAttributeChanged(name);
}

// SVGGeometryElement.

bool SVGGeometryElement::PathDependsOnViewport() {
  return false;
}

float SVGGeometryElement::GetTotalLength(
    bindings::ExceptionState& exception_state) {
  UpdateStyleAndLayoutForNode(*this);

  // Even if no layout object is available, we may still be able to compute
  // length using styles.
  if (!GetLayoutObject() && !EnsureComputedStyle()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "This element is non-rendered element.");
    return 0;
  }
  return AsPath().length();
}

SVGPoint* SVGGeometryElement::GetPointAtLength(
    float length,
    bindings::ExceptionState& exception_state) {
  UpdateStyleAndLayoutForNode(*this);

  if (!EnsureComputedStyle()) {
    exception_state.ThrowDOMException(
        "InvalidStateError", "The element is in an inactive document.");
    return nullptr;
  }

  const Path path = AsPath();
  if (path.IsEmpty()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The element's path is empty.");
    return nullptr;
  }

  if (length < 0) {
    length = 0;
  } else {
    length = std::min(length, path.length());
  }
  return SVGPoint::CreateDetached(path.PointAtLength(length));
}

bool SVGGeometryElement::IsPointInFill(const bindings::DOMPointInit& point) {
  // If either of the x or y properties on point are infinite or NaN, then the
  // method must return false.
  if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
    return false;
  }
  UpdateStyleAndLayoutForNode(*this);

  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  const gfx::PointF local_point(ClampToFloat(point.x), ClampToFloat(point.y));
  return AsPath().Contains(local_point,
                           FillTypeOf(layout_object->Style().FillRule()));
}

bool SVGGeometryElement::IsPointInStroke(const bindings::DOMPointInit& point) {
  // If either of the x or y properties on point are infinite or NaN, then the
  // method must return false.
  if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
    return false;
  }
  UpdateStyleAndLayoutForNode(*this);

  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return false;
  }
  const auto& layout_shape = To<LayoutSVGShape>(*layout_object);

  PathBuilder path(AsPath());
  gfx::PointF local_point(ClampToFloat(point.x), ClampToFloat(point.y));

  AffineTransform root_transform;
  if (layout_shape.HasNonScalingStroke()) {
    // NonScalingStrokeTransformMode::kClearTranslation.
    AffineTransform transform = layout_shape.ComputeNonScalingStrokeTransform();
    transform.SetE(0);
    transform.SetF(0);
    path.Transform(transform);
    local_point = transform.MapPoint(local_point);

    // Un-scale to get back to the root-transform (cheaper than re-computing
    // the root transform from scratch).
    root_transform.Scale(layout_shape.Style().EffectiveZoom())
        .PreConcat(transform);
  } else {
    root_transform = layout_shape.ComputeRootTransform();
  }

  return path.Finalize().StrokeContains(
      local_point,
      svg_layout_support::StrokeDataFor(layout_shape, PathLengthScaleFactor()),
      root_transform);
}

float SVGGeometryElement::PathLengthScaleFactor() {
  // AuthorPathLength(). "A negative value is an error"
  if (!FindAttribute(u"pathLength")) {
    return 1;
  }
  const float author_path_length = PathLength()->BaseVal();
  if (author_path_length < 0) {
    return 1;
  }

  // If the computed path length is zero, then the scale factor will
  // always be zero except if the author path length is also zero - in
  // which case performing the division would yield a NaN. Avoid the
  // division in this case and always return zero.
  const float computed_path_length = AsPath().length();
  if (!computed_path_length) {
    return 0;
  }
  // "A value of zero is valid and must be treated as a scaling factor
  //  of infinity. A value of zero scaled infinitely must remain zero,
  //  while any value greater than zero must become +Infinity."
  // However, since 0 * Infinity is not zero (but rather NaN) per
  // IEEE, we need to make sure to clamp the result below - avoiding
  // the actual Infinity (and using max()) instead.
  return ClampToFloat(computed_path_length / std::fabs(author_path_length));
}

void SVGGeometryElement::SvgAttributeChanged(const QualifiedName& name) {
  LayoutObject* const layout_object = GetLayoutObject();
  if (!name.namespace_uri && IsGeometryAttribute(name.local_name)) {
    if (layout_object) {
      To<LayoutSVGShape>(layout_object)->SetNeedsShapeUpdate();
      MarkForLayout(*layout_object);
    }
    return;
  }
  if (!name.namespace_uri && name.local_name == u"pathLength") {
    if (layout_object) {
      MarkForLayout(*layout_object);
    }
    return;
  }
  SVGGraphicsElement::SvgAttributeChanged(name);
}

// The shapes. Each has a computed style as it gives its outline.

Path SVGCircleElement::AsPath() {
  PathBuilder builder;

  const SVGViewportResolver viewport_resolver(GetLayoutObject());
  const ComputedStyle& style = *GetComputedStyleOrEnsured();

  const float r = ValueForLength(style.R(), viewport_resolver, style,
                                 SVGLengthMode::kOther);
  if (r > 0) {
    const gfx::PointF center =
        PointForLengthPair(style.Cx(), style.Cy(), viewport_resolver, style);
    builder.AddEllipse(center, r, r);
  }
  return builder.Finalize();
}

bool SVGCircleElement::IsGeometryAttribute(
    std::u16string_view local_name) const {
  return local_name == u"r" || local_name == u"cx" || local_name == u"cy";
}

Path SVGEllipseElement::AsPath() {
  PathBuilder builder;

  const SVGViewportResolver viewport_resolver(GetLayoutObject());
  const ComputedStyle& style = *GetComputedStyleOrEnsured();

  gfx::Vector2dF radii =
      VectorForLengthPair(style.Rx(), style.Ry(), viewport_resolver, style);
  if (style.Rx().IsAuto() || radii.x() < 0) {
    radii.set_x(radii.y());
  } else if (style.Ry().IsAuto() || radii.y() < 0) {
    radii.set_y(radii.x());
  }

  // Clamp any remaining negative values to zero to disable rendering. This
  // shouldn't happen, but we still allow negative values to be parsed.
  radii.set_x(std::max(radii.x(), 0.f));
  radii.set_y(std::max(radii.y(), 0.f));

  if (radii.x() || radii.y()) {
    const gfx::PointF center =
        PointForLengthPair(style.Cx(), style.Cy(), viewport_resolver, style);
    builder.AddEllipse(center, radii.x(), radii.y());
  }
  return builder.Finalize();
}

bool SVGEllipseElement::IsGeometryAttribute(
    std::u16string_view local_name) const {
  return local_name == u"cx" || local_name == u"cy" || local_name == u"rx" ||
         local_name == u"ry";
}

Path SVGLineElement::AsPath() {
  PathBuilder builder;
  builder.MoveTo(gfx::PointF(X1()->UserUnits(), Y1()->UserUnits()));
  builder.LineTo(gfx::PointF(X2()->UserUnits(), Y2()->UserUnits()));
  return builder.Finalize();
}

bool SVGLineElement::PathDependsOnViewport() {
  return X1()->BaseValue().IsRelative() || Y1()->BaseValue().IsRelative() ||
         X2()->BaseValue().IsRelative() || Y2()->BaseValue().IsRelative();
}

bool SVGLineElement::IsGeometryAttribute(std::u16string_view local_name) const {
  return local_name == u"x1" || local_name == u"y1" || local_name == u"x2" ||
         local_name == u"y2";
}

SvgPath SVGPathElement::PathData() const {
  if (const ComputedStyle* const style = GetComputedStyleOrEnsured()) {
    const CssValue* const path = style->D();
    return path && CssPathValue::Is(*path)
               ? static_cast<const CssPathValue*>(path)->path()
               : SvgPath();
  }
  const std::u16string* const path = FindAttribute(u"d");
  return path ? ParseSvgPathUntilError(*path) : SvgPath();
}

float SVGPathElement::GetTotalLength(
    bindings::ExceptionState& exception_state) {
  UpdateStyleAndLayoutForNode(*this);
  EnsureComputedStyle();
  return TotalLengthOf(PathData());
}

SVGPoint* SVGPathElement::GetPointAtLength(
    float length,
    bindings::ExceptionState& exception_state) {
  UpdateStyleAndLayoutForNode(*this);
  EnsureComputedStyle();
  const SvgPath path = PathData();
  if (path.empty()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The element's path is empty.");
    return nullptr;
  }

  length = std::clamp(length, 0.0f, TotalLengthOf(path));
  return SVGPoint::CreateDetached(PointAtLengthOf(path, length));
}

Path SVGPathElement::AsPath() {
  const CssValue* const path = GetComputedStyleOrEnsured()->D();
  return path && CssPathValue::Is(*path)
             ? GetUnzoomedPath(static_cast<const CssPathValue&>(*path))
             : Path();
}

bool SVGPathElement::IsGeometryAttribute(std::u16string_view local_name) const {
  return local_name == u"d";
}

Path SVGPolygonElement::AsPath() {
  PathBuilder builder;
  AddPoints(*AnimatedPointList(), builder);
  builder.Close();
  return builder.Finalize();
}

bool SVGPolygonElement::IsGeometryAttribute(
    std::u16string_view local_name) const {
  return local_name == u"points";
}

Path SVGPolylineElement::AsPath() {
  PathBuilder builder;
  AddPoints(*AnimatedPointList(), builder);
  return builder.Finalize();
}

bool SVGPolylineElement::IsGeometryAttribute(
    std::u16string_view local_name) const {
  return local_name == u"points";
}

Path SVGRectElement::AsPath() {
  PathBuilder builder;

  const SVGViewportResolver viewport_resolver(GetLayoutObject());
  const ComputedStyle& style = *GetComputedStyleOrEnsured();

  const gfx::Vector2dF size = VectorForLengthPair(style.Width(), style.Height(),
                                                  viewport_resolver, style);
  if (size.x() < 0 || size.y() < 0 || size.IsZero()) {
    return builder.Finalize();
  }

  const gfx::PointF origin =
      PointForLengthPair(style.X(), style.Y(), viewport_resolver, style);
  const gfx::RectF rect(origin, gfx::SizeF(size.x(), size.y()));

  gfx::Vector2dF radii =
      VectorForLengthPair(style.Rx(), style.Ry(), viewport_resolver, style);
  // Apply the SVG corner radius constraints, per the rect section of the SVG
  // shapes spec: if one of radii.x() and radii.y() is auto or negative, then
  // the other corner radius value is used. If both are auto or negative, then
  // they are both set to 0.
  if (style.Rx().IsAuto() || radii.x() < 0) {
    radii.set_x(std::max(0.f, radii.y()));
  }
  if (style.Ry().IsAuto() || radii.y() < 0) {
    radii.set_y(radii.x());
  }

  if (radii.x() > 0 || radii.y() > 0) {
    // Apply SVG corner radius constraints, continued: if radii.x() is greater
    // than half of the width of the rectangle then its set to half of the
    // width; radii.y() is handled similarly.
    radii.SetToMin(gfx::ScaleVector2d(size, 0.5));
    const gfx::SizeF corner(radii.x(), radii.y());
    builder.AddRoundedRect(FloatRoundedRect(rect, {.top_left = corner,
                                                   .top_right = corner,
                                                   .bottom_left = corner,
                                                   .bottom_right = corner}));
  } else {
    builder.AddRect(rect);
  }
  return builder.Finalize();
}

bool SVGRectElement::IsGeometryAttribute(std::u16string_view local_name) const {
  return local_name == u"x" || local_name == u"y" || local_name == u"width" ||
         local_name == u"height" || local_name == u"rx" || local_name == u"ry";
}

// SVGSVGElement.

float SVGSVGElement::CurrentScale() const {
  return IsConnected() && IsOutermostSVGSVGElement(*this) ? current_scale_ : 1;
}

void SVGSVGElement::SetCurrentScale(float scale) {
  DCHECK(std::isfinite(scale));
  if (!IsConnected() || !IsOutermostSVGSVGElement(*this)) {
    return;
  }
  current_scale_ = scale;
  UpdateUserTransform();
}

SVGPoint* SVGSVGElement::CurrentTranslateFromJavascript() {
  if (!current_translate_) {
    current_translate_ = SVGPoint::CreateCurrentTranslate(*this);
  }
  return current_translate_.Get();
}

gfx::Vector2dF SVGSVGElement::CurrentTranslateOffset() const {
  return current_translate_
             ? gfx::Vector2dF(current_translate_->X(), current_translate_->Y())
             : gfx::Vector2dF();
}

void SVGSVGElement::UpdateUserTransform() {
  if (LayoutObject* const layout_object = GetLayoutObject()) {
    layout_object->SetNeedsLayout();
  }
}

std::optional<float> SVGSVGElement::IntrinsicWidth() {
  if (Width()->BaseValue().IsPercentage()) {
    return std::nullopt;
  }
  return std::max(0.0f, Width()->UserUnits());
}

std::optional<float> SVGSVGElement::IntrinsicHeight() {
  if (Height()->BaseValue().IsPercentage()) {
    return std::nullopt;
  }
  return std::max(0.0f, Height()->UserUnits());
}

gfx::RectF SVGSVGElement::CurrentViewBoxRect() {
  return ViewBoxOf(*this);
}

bool SVGSVGElement::HasEmptyViewBox() const {
  // An invalid one has the base value of an empty one.
  const std::optional<std::array<float, 4>> view_box =
      ParseSVGRect(GetAttribute(u"viewBox").value_or(u""));
  if (!view_box) {
    return false;
  }
  const auto [x, y, width, height] = *view_box;
  return width >= 0 && height >= 0 && gfx::RectF(x, y, width, height).IsEmpty();
}

AffineTransform SVGSVGElement::ViewBoxToViewTransform(
    const gfx::SizeF& viewport_size) {
  return ViewBoxTransformOf(*this, viewport_size);
}

bool SVGSVGElement::SelfHasRelativeLengths() {
  return X()->BaseValue().IsRelative() || Y()->BaseValue().IsRelative() ||
         Width()->BaseValue().IsRelative() ||
         Height()->BaseValue().IsRelative();
}

AffineTransform SVGSVGElement::LocalCoordinateSpaceTransform(CTMScope scope) {
  const LayoutObject* const layout_object = GetLayoutObject();
  gfx::SizeF viewport_size;
  AffineTransform transform;
  if (!IsOutermostSVGSVGElement(*this)) {
    if (layout_object) {
      transform.PreConcat(layout_object->LocalSVGTransform());
    }
    transform.Translate(X()->UserUnits(), Y()->UserUnits());
    if (layout_object) {
      viewport_size =
          To<LayoutSVGViewportContainer>(*layout_object).Viewport().size();
    }
  } else if (layout_object) {
    const auto& root = To<LayoutSVGRoot>(*layout_object);
    if (scope == CTMScope::kScreen) {
      gfx::Transform matrix;
      // Adjust for the zoom level factored into CSS coordinates (WK bug
      // #96361).
      matrix.Scale(1.0 / layout_object->View()->Style().EffectiveZoom());

      // Apply transforms from our ancestor coordinate space, including any
      // non-SVG ancestor transforms.
      matrix.PreConcat(LocalToAbsoluteTransform(*layout_object));

      // At the SVG/HTML boundary (aka LayoutSVGRoot), we need to apply the
      // localToBorderBoxTransform to map an element from SVG viewport
      // coordinates to CSS box coordinates.
      matrix.PreConcat(root.LocalToBorderBoxTransform().ToTransform());
      // Drop any potential non-affine parts, because we're not able to convey
      // that information further anyway until getScreenCTM returns a DOMMatrix
      // (4x4 matrix.)
      return AffineTransform::FromTransform(matrix);
    }
    viewport_size = root.ViewportSize();
  }
  // Blink skips a viewBox without an area, whose transform is the identity.
  transform.PreConcat(ViewBoxToViewTransform(viewport_size));
  return transform;
}

// Those of SVGViewportContainerElement and SVGSVGElement.
void SVGSVGElement::SvgAttributeChanged(const QualifiedName& name) {
  if (name.namespace_uri) {
    SVGGraphicsElement::SvgAttributeChanged(name);
    return;
  }
  const std::u16string_view local_name = name.local_name;
  const bool is_size = local_name == u"width" || local_name == u"height";
  const bool is_view_box = local_name == u"viewBox";
  if (!is_size && !is_view_box && local_name != u"x" && local_name != u"y" &&
      local_name != u"preserveAspectRatio" && local_name != u"zoomAndPan") {
    SVGGraphicsElement::SvgAttributeChanged(name);
    return;
  }
  if (local_name == u"zoomAndPan") {
    had_zoom_and_pan_ = true;
  }

  LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object) {
    return;
  }
  // At the SVG/HTML boundary (aka LayoutSVGRoot), the width and height
  // attributes can affect the replaced size so we need to mark it for updating.
  if ((is_size || is_view_box) && layout_object->IsSVGRoot()) {
    To<LayoutSVGRoot>(layout_object)->IntrinsicSizingInfoChanged();
  }
  if (is_view_box || local_name == u"preserveAspectRatio") {
    layout_object->SetNeedsTransformUpdate();
  }
  MarkForLayout(*layout_object);
}

bool SVGSVGElement::ZoomAndPanEnabled() const {
  // SVGZoomAndPan::ParseAttribute() reads only as far as its word goes, and
  // takes an attribute that has left for one that it does not know, not for
  // the one that the element starts with.
  const std::u16string* const value = FindAttribute(u"zoomAndPan");
  return value ? value->starts_with(u"magnify") : !had_zoom_and_pan_;
}

}  // namespace mitto
