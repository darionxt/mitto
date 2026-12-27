// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2004, 2005, 2006, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) 2005 Eric Seidel <eric@webkit.org>
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2010 Igalia, S.L.
// Copyright (C) 2008 Alex Mathews <possessedpenguinbob@gmail.com>
// Copyright (C) 2012 University of Szeged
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
// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: cc/paint/filter_operation.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_resource_container.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_resources.cc
// Upstream: third_party/blink/renderer/core/paint/filter_effect_builder.cc
// Upstream: third_party/blink/renderer/core/style/filter_operation.cc
// Upstream: third_party/blink/renderer/core/style/filter_operations.cc
// Upstream: third_party/blink/renderer/core/svg/graphics/filters/svg_filter_builder.cc
// Upstream: third_party/blink/renderer/core/svg/svg_filter_primitive_standard_attributes.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_composite.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_displacement_map.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_drop_shadow.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_gaussian_blur.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_morphology.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_offset.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/fe_tile.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/filter.cc
// Upstream: third_party/blink/renderer/platform/graphics/filters/filter_effect.cc

#include "mitto/layout/filter_rects.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <string>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/element.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_length.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/svg/svg_resources.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/shadow_list.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/vector2d_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// The values of enumerations, as the interfaces have them.
constexpr uint16_t kUnitTypeObjectBoundingBox = 2;
constexpr uint16_t kCompositeOperatorIn = 2;
constexpr uint16_t kCompositeOperatorAtop = 4;
constexpr uint16_t kCompositeOperatorArithmetic = 6;

// How far a blur goes. FEGaussianBlur takes half of its kernel for a standard
// deviation, three times, as the blur is three box blurs.
float BlurOutset(float std_deviation, FilterBounds bounds) {
  if (bounds == FilterBounds::kComposited) {
    return 3 * std_deviation;
  }
  if (!std_deviation) {
    return 0;
  }
  // Blink's own conversion has no defined result for a very large one.
  const auto box_width = base::saturated_cast<int>(std::floor(
      std_deviation * (3 / 4.f * std::sqrt(2 * std::numbers::pi_v<float>)) +
      0.5f));
  return 3.0f * std::max(2, box_width) * 0.5f;
}

// FEGaussianBlur::MapEffect().
gfx::RectF Blur(const gfx::RectF& rect,
                float std_x,
                float std_y,
                FilterBounds bounds) {
  gfx::RectF result = rect;
  result.Outset(
      gfx::OutsetsF::VH(BlurOutset(std_y, bounds), BlurOutset(std_x, bounds)));
  return result;
}

// FEDropShadow::MapEffect().
gfx::RectF DropShadow(const gfx::RectF& rect,
                      float std_x,
                      float std_y,
                      const gfx::Vector2dF& offset,
                      FilterBounds bounds) {
  return gfx::UnionRects(Blur(rect + offset, std_x, std_y, bounds), rect);
}

// `element` as the primitive that SVGFilterBuilder::BuildGraph() builds an
// effect for, or null.
SVGFilterPrimitiveStandardAttributes* PrimitiveOf(Element& element) {
  if (!IsSVGElement(&element) ||
      !static_cast<SVGElement&>(element).IsFilterEffect()) {
    return nullptr;
  }
  // Blink builds none of those that a color of their style is for without it.
  if (!element.GetComputedStyle() &&
      (IsSVGElementNamed(&element, u"feDiffuseLighting") ||
       IsSVGElementNamed(&element, u"feDropShadow") ||
       IsSVGElementNamed(&element, u"feFlood") ||
       IsSVGElementNamed(&element, u"feSpecularLighting"))) {
    return nullptr;
  }
  return static_cast<SVGFilterPrimitiveStandardAttributes*>(&element);
}

// Whether SVGFilterBuilder::Add() drops the effect with the name `result`, as
// that is one of the standard inputs'.
bool IsNameOfSource(const std::u16string& result) {
  return result == u"SourceGraphic" || result == u"SourceAlpha";
}

// Whether `length`, a side of a <filter>, is of any extent. One that depends on
// the box is taken as if the box made it so.
bool HasExtent(SVGAnimatedLength& length) {
  return length.UserUnitsIn(0) > 0 || length.UserUnitsIn(1e6f) > 0;
}

// Whether the Filter that FilterEffectBuilder::BuildReferenceFilter() makes of
// `element` has a last effect, for a box with a size.
bool HasEffects(SVGFilterElement& element) {
  if (!HasExtent(*element.Width()) || !HasExtent(*element.Height())) {
    return false;
  }
  for (Element* child = element.FirstElementChild(); child;
       child = child->NextElementSibling()) {
    SVGFilterPrimitiveStandardAttributes* const primitive = PrimitiveOf(*child);
    if (primitive && !IsNameOfSource(primitive->Result()->BaseVal())) {
      return true;
    }
  }
  return false;
}

// Whether anything comes of `filter`, of the style of `object`.
bool HasEffect(const LayoutObject& object, const FilterOperation& filter) {
  if (filter.function != CssValueId::kInvalid) {
    return true;
  }
  SVGFilterElement* const element =
      svg_resources::FilterFor(object, std::get<CssUrlData>(filter.value));
  return element && HasEffects(*element);
}

// The Filter of a ReferenceFilterOperation, with its effects as they are met.
class ReferenceFilter {
  CPPGC_STACK_ALLOCATED();

 public:
  ReferenceFilter(SVGFilterElement& element,
                  const FilterGeometry& geometry,
                  FilterBounds bounds)
      : element_(element),
        bounds_(bounds),
        reference_box_(geometry.reference_box),
        viewport_(geometry.viewport),
        scale_(geometry.zoom),
        scales_by_bounding_box_(element.PrimitiveUnits()->BaseVal() ==
                                kUnitTypeObjectBoundingBox),
        region_(ResolveRectangle(
            *element.X(),
            *element.Y(),
            *element.Width(),
            *element.Height(),
            element.FilterUnits()->BaseVal() == kUnitTypeObjectBoundingBox)) {}

  // ReferenceFilterOperation::MapRect(). Called once.
  gfx::RectF MapRect(const gfx::RectF& rect);

 private:
  // What a FilterEffect makes of the rectangle.
  struct Effect {
    gfx::RectF rect;
    // FilterPrimitiveSubregion(), unzoomed.
    gfx::RectF subregion;
    // Of kFilterEffectTypeSourceInput.
    bool is_source = false;
  };

  // LayoutSVGResourceContainer::ResolveRectangle().
  gfx::RectF ResolveRectangle(SVGAnimatedLength& x,
                              SVGAnimatedLength& y,
                              SVGAnimatedLength& width,
                              SVGAnimatedLength& height,
                              bool in_bounding_box) const;
  float Resolve(SVGAnimatedLength& length,
                bool in_bounding_box,
                bool is_horizontal) const;

  // Filter::ApplyHorizontalScale() and ApplyVerticalScale().
  float ScaleX(float value) const {
    return scale_ *
           (scales_by_bounding_box_ ? value * reference_box_.width() : value);
  }
  float ScaleY(float value) const {
    return scale_ *
           (scales_by_bounding_box_ ? value * reference_box_.height() : value);
  }

  // SVGFilterBuilder::GetEffectById().
  Effect Input(const Element& element, const std::u16string& attribute) const;
  // The inputs of `primitive`, from its `in` on.
  std::vector<Effect> InputsOf(
      SVGFilterPrimitiveStandardAttributes& primitive) const;
  // The subregion that SetStandardAttributes() gives.
  gfx::RectF SubregionOf(SVGFilterPrimitiveStandardAttributes& primitive,
                         const std::vector<Effect>& inputs) const;
  // MapInputs() and MapEffect(). Nothing for an effect that may draw where its
  // input is transparent, and so in all of its bounds.
  std::optional<gfx::RectF> Map(SVGFilterPrimitiveStandardAttributes& primitive,
                                const std::vector<Effect>& inputs) const;

  SVGFilterElement& element_;
  const FilterBounds bounds_;
  const gfx::RectF reference_box_;
  const std::optional<gfx::SizeF> viewport_;
  const float scale_;
  const bool scales_by_bounding_box_;
  const gfx::RectF region_;
  // The standard inputs, and what has a `result`.
  std::map<std::u16string, Effect> effects_;
  std::optional<Effect> last_effect_;
};

float ReferenceFilter::Resolve(SVGAnimatedLength& length,
                               bool in_bounding_box,
                               bool is_horizontal) const {
  if (in_bounding_box) {
    // ObjectBoundingBoxUnitToUserUnits().
    const float dimension =
        is_horizontal ? reference_box_.width() : reference_box_.height();
    return length.BaseValue().IsPercentage() ? length.UserUnitsIn(dimension)
                                             : length.UserUnits() * dimension;
  }
  return viewport_ ? length.UserUnitsIn(is_horizontal ? viewport_->width()
                                                      : viewport_->height())
                   : length.UserUnits();
}

gfx::RectF ReferenceFilter::ResolveRectangle(SVGAnimatedLength& x,
                                             SVGAnimatedLength& y,
                                             SVGAnimatedLength& width,
                                             SVGAnimatedLength& height,
                                             bool in_bounding_box) const {
  gfx::RectF rect(Resolve(x, in_bounding_box, /*is_horizontal=*/true),
                  Resolve(y, in_bounding_box, /*is_horizontal=*/false),
                  Resolve(width, in_bounding_box, /*is_horizontal=*/true),
                  Resolve(height, in_bounding_box, /*is_horizontal=*/false));
  if (in_bounding_box) {
    rect += reference_box_.OffsetFromOrigin();
  }
  return rect;
}

ReferenceFilter::Effect ReferenceFilter::Input(
    const Element& element,
    const std::u16string& attribute) const {
  if (const auto found = effects_.find(
          element.GetAttribute(attribute).value_or(std::u16string()));
      found != effects_.end()) {
    return found->second;
  }
  // Fallback to the 'SourceGraphic' input.
  return last_effect_ ? *last_effect_ : effects_.at(u"SourceGraphic");
}

std::vector<ReferenceFilter::Effect> ReferenceFilter::InputsOf(
    SVGFilterPrimitiveStandardAttributes& primitive) const {
  std::vector<Effect> inputs;
  if (IsSVGElementNamed(&primitive, u"feFlood") ||
      IsSVGElementNamed(&primitive, u"feImage") ||
      IsSVGElementNamed(&primitive, u"feTurbulence")) {
    return inputs;
  }
  if (IsSVGElementNamed(&primitive, u"feMerge")) {
    for (Element* child = primitive.FirstElementChild(); child;
         child = child->NextElementSibling()) {
      if (IsSVGElementNamed(child, u"feMergeNode")) {
        inputs.push_back(Input(*child, u"in"));
      }
    }
    return inputs;
  }

  inputs.push_back(Input(primitive, u"in"));
  if (IsSVGElementNamed(&primitive, u"feBlend") ||
      IsSVGElementNamed(&primitive, u"feComposite") ||
      IsSVGElementNamed(&primitive, u"feDisplacementMap")) {
    inputs.push_back(Input(primitive, u"in2"));
  }
  return inputs;
}

gfx::RectF ReferenceFilter::SubregionOf(
    SVGFilterPrimitiveStandardAttributes& primitive,
    const std::vector<Effect>& inputs) const {
  // DefaultFilterPrimitiveSubregion():
  // https://drafts.fxtf.org/filter-effects/#FilterPrimitiveSubRegion
  gfx::RectF subregion;
  if (inputs.empty() || IsSVGElementNamed(&primitive, u"feTile") ||
      std::ranges::any_of(inputs, &Effect::is_source)) {
    subregion = region_;
  } else {
    // "x, y, width and height default to the union (i.e., tightest fitting
    // bounding box) of the subregions defined for all referenced nodes."
    for (const Effect& input : inputs) {
      subregion.Union(input.subregion);
    }
  }

  const gfx::RectF boundaries =
      ResolveRectangle(*primitive.X(), *primitive.Y(), *primitive.Width(),
                       *primitive.Height(), scales_by_bounding_box_);
  if (primitive.HasAttribute(u"x")) {
    subregion.set_x(boundaries.x());
  }
  if (primitive.HasAttribute(u"y")) {
    subregion.set_y(boundaries.y());
  }
  if (primitive.HasAttribute(u"width")) {
    subregion.set_width(boundaries.width());
  }
  if (primitive.HasAttribute(u"height")) {
    subregion.set_height(boundaries.height());
  }
  return subregion;
}

// FEComposite::MapInputs(), and nothing if AffectsTransparentPixels().
std::optional<gfx::RectF> MapComposite(SVGFECompositeElement& element,
                                       const gfx::RectF& i1,
                                       const gfx::RectF& i2) {
  switch (element.SvgOperator()->BaseVal()) {
    case kCompositeOperatorIn:
      // 'in' has output only in the intersection of both inputs.
      return gfx::IntersectRects(i1, i2);
    case kCompositeOperatorAtop:
      // 'atop' has output only in the extents of the second input.
      return i2;
    case kCompositeOperatorArithmetic: {
      // result(i1,i2) = k1*i1*i2 + k2*i1 + k3*i2 + k4
      //
      // (The below is not a complete breakdown of cases.)
      //
      // Arithmetic with positive k4 may influence the complete filter primitive
      // region. [k4 > 0 => result(0,0) = k4 => result(i1,i2) >= k4]
      if (element.K4()->BaseVal() > 0) {
        return std::nullopt;
      }
      const bool k2_is_positive = element.K2()->BaseVal() > 0;
      const bool k3_is_positive = element.K3()->BaseVal() > 0;
      // If both K2 or K3 are positive, both i1 and i2 appear. Fall through to
      // use union.
      if (k2_is_positive && k3_is_positive) {
        break;
      }
      // If k2 > 0, output can be produced whenever i1 is non-transparent.
      // [k3 = k4 = 0 => result(i1,i2) = k1*i1*i2 + k2*i1 = (k1*i2 + k2)*i1]
      if (k2_is_positive) {
        return i1;
      }
      // If k3 > 0, output can be produced whenever i2 is non-transparent.
      // [k2 = k4 = 0 => result(i1,i2) = k1*i1*i2 + k3*i2 = (k1*i1 + k3)*i2]
      if (k3_is_positive) {
        return i2;
      }
      // If just k1 is positive, output will only be produce where both inputs
      // are non-transparent. Use intersection.
      // [k1 > 0 and k2 = k3 = k4 = 0 => result(i1,i2) = k1*i1*i2]
      if (element.K1()->BaseVal() > 0) {
        return gfx::IntersectRects(i1, i2);
      }
      // [k1 = k2 = k3 = k4 = 0 => result(i1,i2) = 0]
      return gfx::RectF();
    }
    default:
      break;
  }
  // Take the union of both input effects.
  return gfx::UnionRects(i1, i2);
}

std::optional<gfx::RectF> ReferenceFilter::Map(
    SVGFilterPrimitiveStandardAttributes& primitive,
    const std::vector<Effect>& inputs) const {
  if (inputs.empty() || IsSVGElementNamed(&primitive, u"feTile")) {
    return std::nullopt;
  }
  gfx::RectF rect;
  for (const Effect& input : inputs) {
    rect.Union(input.rect);
  }

  if (IsSVGElementNamed(&primitive, u"feBlend") ||
      IsSVGElementNamed(&primitive, u"feColorMatrix") ||
      IsSVGElementNamed(&primitive, u"feComponentTransfer") ||
      IsSVGElementNamed(&primitive, u"feMerge")) {
    return rect;
  }
  if (IsSVGElementNamed(&primitive, u"feComposite")) {
    return MapComposite(static_cast<SVGFECompositeElement&>(primitive),
                        inputs[0].rect, inputs[1].rect);
  }
  if (IsSVGElementNamed(&primitive, u"feDisplacementMap")) {
    const float half_scale =
        std::abs(static_cast<SVGFEDisplacementMapElement&>(primitive)
                     .Scale()
                     ->BaseVal()) /
        2;
    rect = inputs[0].rect;
    rect.Outset(gfx::OutsetsF::VH(ScaleY(half_scale), ScaleX(half_scale)));
    return rect;
  }
  if (IsSVGElementNamed(&primitive, u"feDropShadow")) {
    auto& shadow = static_cast<SVGFEDropShadowElement&>(primitive);
    return DropShadow(rect,
                      ScaleX(std::max(0.0f, shadow.StdDeviationX()->BaseVal())),
                      ScaleY(std::max(0.0f, shadow.StdDeviationY()->BaseVal())),
                      gfx::Vector2dF(ScaleX(shadow.Dx()->BaseVal()),
                                     ScaleY(shadow.Dy()->BaseVal())),
                      bounds_);
  }
  if (IsSVGElementNamed(&primitive, u"feGaussianBlur")) {
    // "A negative value or a value of zero disables the effect of the given
    // filter primitive (i.e., the result is the filter input image)."
    auto& blur = static_cast<SVGFEGaussianBlurElement&>(primitive);
    return Blur(rect, ScaleX(std::max(0.0f, blur.StdDeviationX()->BaseVal())),
                ScaleY(std::max(0.0f, blur.StdDeviationY()->BaseVal())),
                bounds_);
  }
  if (IsSVGElementNamed(&primitive, u"feMorphology")) {
    auto& morphology = static_cast<SVGFEMorphologyElement&>(primitive);
    rect.Outset(gfx::OutsetsF::VH(
        ScaleY(std::max(0.0f, morphology.RadiusY()->BaseVal())),
        ScaleX(std::max(0.0f, morphology.RadiusX()->BaseVal()))));
    return rect;
  }
  if (IsSVGElementNamed(&primitive, u"feOffset")) {
    auto& offset = static_cast<SVGFEOffsetElement&>(primitive);
    rect.Offset(ScaleX(offset.Dx()->BaseVal()), ScaleY(offset.Dy()->BaseVal()));
    return rect;
  }
  // feDiffuseLighting and feSpecularLighting, which light what is transparent
  // too, and feConvolveMatrix, for which Blink adds the kernel to the
  // rectangle.
  return std::nullopt;
}

gfx::RectF ReferenceFilter::MapRect(const gfx::RectF& rect) {
  // If the filter has an empty region, then it has no primitives, since the
  // behavior in these two cases (no primitives, empty region) should match.
  if (region_.IsEmpty()) {
    return rect;
  }
  // Unlike CSS's, filters of SVG's clip to their primitive subregion, and so
  // does the source, but not for the compositor.
  const Effect source{
      bounds_ == FilterBounds::kComposited
          ? rect
          : gfx::IntersectRects(rect, gfx::ScaleRect(region_, scale_)),
      gfx::RectF(),
      /*is_source=*/true};
  effects_.emplace(u"SourceGraphic", source);
  effects_.emplace(u"SourceAlpha", source);

  for (Element* child = element_.FirstElementChild(); child;
       child = child->NextElementSibling()) {
    SVGFilterPrimitiveStandardAttributes* const primitive = PrimitiveOf(*child);
    if (!primitive) {
      continue;
    }

    const std::vector<Effect> inputs = InputsOf(*primitive);
    Effect effect;
    effect.subregion = SubregionOf(*primitive, inputs);
    // FilterEffect::AbsoluteBounds().
    gfx::RectF bounds = region_;
    if (!effect.subregion.IsEmpty()) {
      bounds.Intersect(effect.subregion);
    }
    bounds.Scale(scale_);
    const std::optional<gfx::RectF> mapped = Map(*primitive, inputs);
    effect.rect = mapped ? gfx::IntersectRects(*mapped, bounds) : bounds;

    // SVGFilterBuilder::Add().
    const std::u16string id = primitive->Result()->BaseVal();
    if (IsNameOfSource(id)) {
      continue;
    }
    if (!id.empty()) {
      effects_.insert_or_assign(id, effect);
    }
    last_effect_ = effect;
  }
  return last_effect_ ? last_effect_->rect : rect;
}

}  // namespace

bool HasFilterEffect(const LayoutObject& object,
                     const FilterOperations& filters) {
  if (std::ranges::any_of(filters, [&object](const FilterOperation& filter) {
        return HasEffect(object, filter);
      })) {
    return true;
  }
  // SVGElementResourceClient::UpdateFilterData(): "If the referenced filter
  // exists but does not contain any primitives, then the rendering of the
  // element should be disabled." Blink does so for a box in an svg whose only
  // filter that is, by an opacity of 0.
  return object.IsSVGChild() && !HasLayer(object) && filters.size() == 1 &&
         svg_resources::FilterFor(object,
                                  std::get<CssUrlData>(filters[0].value));
}

bool HasReferenceFilterEffect(const LayoutObject& object,
                              const FilterOperations& filters) {
  return std::ranges::any_of(filters, [&object](const FilterOperation& filter) {
    return filter.function == CssValueId::kInvalid && HasEffect(object, filter);
  });
}

bool HasFilterEffectThatMovesPixels(const LayoutObject& object,
                                    const FilterOperations& filters) {
  return std::ranges::any_of(filters, [&object](const FilterOperation& filter) {
    // FilterOperation::MovesPixels().
    return (filter.function == CssValueId::kInvalid ||
            filter.function == CssValueId::kBlur ||
            filter.function == CssValueId::kDropShadow) &&
           HasEffect(object, filter);
  });
}

bool HasReflection(const LayoutObject& object) {
  return object.Style().HasBoxReflect() && IsA<LayoutBox>(object) &&
         !object.IsSVGChild();
}

gfx::RectF MapRectForFilters(const LayoutObject& object,
                             const FilterOperations& filters,
                             const FilterGeometry& geometry,
                             FilterBounds bounds,
                             const gfx::RectF& rect) {
  gfx::RectF result = rect;
  for (const FilterOperation& filter : filters) {
    if (filter.function == CssValueId::kBlur) {
      const float std_deviation =
          geometry.shorthand_scale *
          FloatValueForLength(std::get<Length>(filter.value), 0);
      result = Blur(result, std_deviation, std_deviation, bounds);
    } else if (filter.function == CssValueId::kDropShadow) {
      const auto& shadow = std::get<ShadowData>(filter.value);
      // The blur value is stored in sigma form.
      const float std_deviation = geometry.shorthand_scale * shadow.blur;
      gfx::Vector2dF offset =
          gfx::ScaleVector2d(shadow.offset, geometry.shorthand_scale);
      if (bounds == FilterBounds::kComposited) {
        offset = gfx::ToFlooredVector2d(offset);
      }
      result = DropShadow(result, std_deviation, std_deviation, offset, bounds);
    } else if (filter.function == CssValueId::kInvalid) {
      if (SVGFilterElement* const element = svg_resources::FilterFor(
              object, std::get<CssUrlData>(filter.value))) {
        result = ReferenceFilter(*element, geometry, bounds).MapRect(result);
      }
    }
    if (bounds == FilterBounds::kComposited) {
      result = gfx::RectF(gfx::ToEnclosingRect(result));
    }
  }
  return result;
}

}  // namespace mitto
