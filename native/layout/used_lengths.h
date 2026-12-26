// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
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
// What a box that has been laid out gives for the properties whose resolved
// value is the used one, and for those whose percentages are of its border
// box: transform, transform-origin and perspective-origin.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/platform/transforms/translate_transform_operation.h

#ifndef MITTO_LAYOUT_USED_LENGTHS_H_
#define MITTO_LAYOUT_USED_LENGTHS_H_

#include <optional>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/computed_value.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class ComputedStyle;
class CssValue;
class LayoutBox;
class LayoutObject;

class BoxUsedLengths final : public UsedLengths {
  STACK_ALLOCATED();

 public:
  explicit BoxUsedLengths(const LayoutObject& layout_object)
      : layout_object_(layout_object) {}
  BoxUsedLengths(const BoxUsedLengths&) = delete;
  BoxUsedLengths& operator=(const BoxUsedLengths&) = delete;

  // Whether layout does not have everything yet that Blink goes by for the
  // property, which may be a logical one or a shorthand too.
  bool IsKnownGap(CssPropertyId property) const;

  // The resolved value of transform, transform-origin or perspective-origin,
  // which ComputedStyleUtils::ResolvedTransform() and the longhands'
  // CSSValueFromComputedStyleInternal() give from the border box. `style` is
  // the computed style that is asked for. The box may have another: that of a
  // pseudo-element with display: contents is an inline box with only what it
  // inherits. Null for another longhand.
  scoped_refptr<const CssValue> TransformValueOf(
      CssPropertyId longhand,
      const ComputedStyle& style) const;

  // The computed value of transform, for which
  // ComputedStyleUtils::ComputedTransformList() goes by the same box.
  scoped_refptr<const CssValue> ComputedTransformList(
      const ComputedStyle& style) const;

  // UsedLengths.
  std::optional<float> LengthOf(CssPropertyId longhand) const override;
  std::optional<UsedGridTracks> GridTracksOf(
      CssPropertyId longhand) const override;

 private:
  // ComputedStyleUtils::ReferenceBoxForTransform(): the border box of a box,
  // and nothing of another object, which SVG's would have otherwise.
  gfx::RectF ReferenceBoxForTransform() const;
  // ComputedStyleUtils::ValueForPositionOffset().
  std::optional<float> PositionOffset(CssPropertyId property) const;

  const LayoutObject& layout_object_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_USED_LENGTHS_H_
