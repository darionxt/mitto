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
// What the url()s in the style of a box refer to: a <clipPath>, a <marker> or
// a paint. Blink's boxes are clients of their resources, which tell them of
// each change. Here they look for them when they need them, in the tree of the
// element that the style is of.
//
// Upstream: third_party/blink/renderer/core/css/css_uri_value.cc
// Upstream: third_party/blink/renderer/core/css/css_url_data.cc
// Upstream: third_party/blink/renderer/core/css/resolver/element_style_resources.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_resources.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_resources.cc

#ifndef MITTO_LAYOUT_SVG_SVG_RESOURCES_H_
#define MITTO_LAYOUT_SVG_SVG_RESOURCES_H_

#include "mitto/css/css_value_id.h"

namespace gfx {
class RectF;
}  // namespace gfx

namespace mitto {

class CssUrlData;
class CssValue;
class LayoutObject;
class LayoutSVGHiddenContainer;
class SVGFilterElement;
struct SvgPaint;

namespace svg_resources {

// GetSVGResourceAsType() of the resources that have contents of their own: the
// box of the <clipPath> or the <marker> that `url`, a url() or null in the
// style of `object`, refers to. Null if there is none, or if the reference
// leads back into the contents that it is met in.
const LayoutSVGHiddenContainer* ClipperFor(const LayoutObject& object,
                                           const CssValue* url);
const LayoutSVGHiddenContainer* MarkerFor(const LayoutObject& object,
                                          const CssValue* url);

// The <filter> that `url`, in the style of `object`, refers to, with a box or
// without one. Null if there is none in the document of `object`.
SVGFilterElement* FilterFor(const LayoutObject& object, const CssUrlData& url);

// Whether `paint`, of the style of `object`, is a color or refers to a paint.
bool HasPaintServer(const LayoutObject& object, const SvgPaint& paint);

// The box of `object`, one in an svg, that `geometry_box` names.
gfx::RectF ReferenceBoxForEffects(const LayoutObject& object,
                                  CssValueId geometry_box);

}  // namespace svg_resources

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_RESOURCES_H_
