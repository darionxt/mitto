// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_uri_value.cc
// Upstream: third_party/blink/renderer/core/css/css_url_data.cc
// Upstream: third_party/blink/renderer/core/css/resolver/element_style_resources.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_resources.cc

#include "mitto/layout/svg/svg_resources.h"

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/svg_element.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_hidden_container.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/style_paint_types.h"
#include "ui/gfx/geometry/rect_f.h"
#include "url/gurl.h"
#include "url/url_canon.h"
#include "url/url_util.h"

namespace mitto::svg_resources {

namespace {

// CSSUrlData::IsLocal().
bool IsLocal(const CssUrlData& url, const Document& document) {
  return url.IsLocal() || url.ResolvedUrl().GetWithoutRef() ==
                              GURL(document.url()).GetWithoutRef();
}

// The box of the element that `url`, in the style of `object`, refers to, or
// null. A document that is not this one is not loaded, and so is as one that
// failed to load.
const LayoutSVGHiddenContainer* ResourceFor(const LayoutObject& object,
                                            const CssUrlData& url) {
  const Node* const node = object.GetNode();
  if (!node || !IsLocal(url, node->GetDocument())) {
    return nullptr;
  }
  // CSSURIValue::NormalizedFragmentIdentifier().
  url::RawCanonOutputW<1024> decoded;
  url::DecodeUrlEscapeSequences(
      url.ResolvedUrl().ref(), url::DecodeUrlMode::kUtf8OrIsomorphic, &decoded);
  const std::u16string id(decoded.view());
  if (id.empty()) {
    return nullptr;
  }

  const ShadowRoot* const shadow_root = node->ContainingShadowRoot();
  const Element* const element = shadow_root
                                     ? shadow_root->GetElementById(id)
                                     : node->GetDocument().GetElementById(id);
  return element
             ? DynamicTo<LayoutSVGHiddenContainer>(element->GetLayoutObject())
             : nullptr;
}

// The same for a resource with contents, of an element of `local_name`. Blink
// looks for circles of references among all the resources once, and drops one
// reference of each. Here the one that would close the circle is dropped.
const LayoutSVGHiddenContainer* ResourceWithContentsFor(
    const LayoutObject& object,
    const CssValue* url,
    std::u16string_view local_name) {
  const auto* const uri_value = DynamicTo<CssUriValue>(url);
  if (!uri_value) {
    return nullptr;
  }
  const LayoutSVGHiddenContainer* const resource =
      ResourceFor(object, uri_value->UrlData());
  return resource && !resource->IsInUse() &&
                 IsSVGElementNamed(resource->GetElement(), local_name)
             ? resource
             : nullptr;
}

}  // namespace

const LayoutSVGHiddenContainer* ClipperFor(const LayoutObject& object,
                                           const CssValue* url) {
  return ResourceWithContentsFor(object, url, u"clipPath");
}

const LayoutSVGHiddenContainer* MarkerFor(const LayoutObject& object,
                                          const CssValue* url) {
  return ResourceWithContentsFor(object, url, u"marker");
}

bool HasPaintServer(const LayoutObject& object, const SvgPaint& paint) {
  switch (paint.type) {
    case SvgPaint::Type::kColor:
    case SvgPaint::Type::kUrlColor:
      return true;
    case SvgPaint::Type::kUrl:
    case SvgPaint::Type::kUrlNone: {
      const LayoutSVGHiddenContainer* const resource =
          paint.url ? ResourceFor(object, *paint.url) : nullptr;
      if (!resource) {
        return false;
      }
      const Element* const element = resource->GetElement();
      return IsSVGElementNamed(element, u"linearGradient") ||
             IsSVGElementNamed(element, u"radialGradient") ||
             IsSVGElementNamed(element, u"pattern");
    }
    case SvgPaint::Type::kNone:
    case SvgPaint::Type::kContextFill:
    case SvgPaint::Type::kContextStroke:
      return false;
  }
}

gfx::RectF ReferenceBoxForEffects(const LayoutObject& object,
                                  CssValueId geometry_box) {
  DCHECK(object.IsSVGChild());
  // Text "sub-elements" (<tspan>, <textpath>, <a>) should use the entire
  // <text>s object bounding box rather then their own.
  // https://svgwg.org/svg2-draft/text.html#ObjectBoundingBoxUnitsTextObjects
  const LayoutObject* const obb_layout_object =
      object.IsSVGInline() ? LayoutSVGText::LocateLayoutSVGTextAncestor(&object)
                           : &object;
  DCHECK(obb_layout_object);

  switch (geometry_box) {
    case CssValueId::kPaddingBox:
    case CssValueId::kContentBox:
    case CssValueId::kFillBox:
      return obb_layout_object->ObjectBoundingBox();
    case CssValueId::kMarginBox:
    case CssValueId::kBorderBox:
    case CssValueId::kStrokeBox:
      return obb_layout_object->StrokeBoundingBox();
    case CssValueId::kViewBox:
      return gfx::RectF(
          SVGViewportResolver(*obb_layout_object).ResolveViewport());
    default:
      NOTREACHED();
  }
}

}  // namespace mitto::svg_resources
