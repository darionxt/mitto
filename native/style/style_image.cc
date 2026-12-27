// Copyright (C) 2011 Apple Inc.  All rights reserved.
// Copyright (C) 2008 Apple Inc.  All rights reserved.
// Copyright (C) 2015 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// Copyright 2023 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_crossfade_value.cc
// Upstream: third_party/blink/renderer/core/css/css_gradient_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_set_value.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_state.cc
// Upstream: third_party/blink/renderer/core/style/style_crossfade_image.cc
// Upstream: third_party/blink/renderer/core/style/style_image_computed_css_value_builder.cc

#include "mitto/style/style_image.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "mitto/css/color.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/color_resolution.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/system_colors.h"

namespace mitto {

namespace {

using Value = scoped_refptr<const CssValue>;
using Primitive = scoped_refptr<const CssPrimitiveValue>;
using Stop = CssGradientValue::Stop;

bool IsNone(const CssValue& value) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword && keyword->value_id() == CssValueId::kNone;
}

// What a gradient's parts become when the style is built: pixels, degrees,
// percentages and colors.
class Resolver {
  STACK_ALLOCATED();

 public:
  explicit Resolver(StyleResolverState& state) : state_(state) {}

  // StyleResolverState::ResolveGradients().
  Value Resolve(const CssValue& value) const {
    return Resolve(value, /*in_image_set=*/false);
  }

  static CssGradientValue::Common CommonOf(const CssGradientValue& gradient) {
    CssGradientValue::Common common;
    common.is_repeating = gradient.IsRepeating();
    common.interpolation = gradient.interpolation();
    common.stops = gradient.Stops();
    return common;
  }

 private:
  // An image within image-set() keeps the weights of its cross-fades as they
  // are, as StyleImageComputedCSSValueBuilder::BuildImageSet() does.
  Value Resolve(const CssValue& value, bool in_image_set) const {
    if (const auto* const pair = DynamicTo<CssLightDarkValuePair>(&value)) {
      const CssValue& image =
          state_.builder().DarkColorScheme() ? pair->Dark() : pair->Light();
      // https://drafts.csswg.org/css-color-5/#valdef-light-dark-none
      return IsNone(image)
                 ? base::MakeRefCounted<CssColorImageValue>(
                       base::MakeRefCounted<CssColor>(Color::kTransparent))
                 : Resolve(image, in_image_set);
    }
    if (const auto* const gradient =
            DynamicTo<CssLinearGradientValue>(&value)) {
      return ResolveLinear(*gradient);
    }
    if (const auto* const gradient =
            DynamicTo<CssRadialGradientValue>(&value)) {
      return ResolveRadial(*gradient);
    }
    if (const auto* const gradient = DynamicTo<CssConicGradientValue>(&value)) {
      CssGradientValue::Common common = CommonOf(*gradient);
      for (Stop& stop : common.stops) {
        stop = {.offset = ResolveAngle(stop.offset.get()),
                .color = ResolveColor(stop.color.get())};
      }
      return base::MakeRefCounted<CssConicGradientValue>(
          ResolveAngle(gradient->FromAngle()),
          ResolvePosition(gradient->Center()), std::move(common));
    }
    if (const auto* const gradient =
            DynamicTo<CssDeprecatedGradientValue>(&value)) {
      return base::MakeRefCounted<CssDeprecatedGradientValue>(
          ResolveEnd(gradient->First()), ResolveEnd(gradient->Second()),
          ResolveStops(gradient->Stops()));
    }
    if (const auto* const image = DynamicTo<CssColorImageValue>(&value)) {
      return base::MakeRefCounted<CssColorImageValue>(
          ResolveColor(&image->color()));
    }
    if (const auto* const image = DynamicTo<CssCrossfadeValue>(&value)) {
      Value from = Resolve(image->FromImage(), in_image_set);
      Value to = Resolve(image->ToImage(), in_image_set);
      Primitive weight = in_image_set
                             ? base::WrapRefCounted(&image->Percentage())
                             : ResolveWeight(image->Percentage());
      // CSSCrossfadeValue::ResolveValuesIfNeeded(): one with nothing to resolve
      // stays itself, as the boxes of all the elements that the declaration is
      // for are clients of the same one (StyleImages::AddClient()).
      if (from == &image->FromImage() && to == &image->ToImage() &&
          weight == &image->Percentage()) {
        return base::WrapRefCounted(&value);
      }
      return base::MakeRefCounted<CssCrossfadeValue>(
          image->syntax(), std::move(from), std::move(to), std::move(weight));
    }
    if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
      std::vector<CssImageSetValue::Option> options = set->Options();
      for (CssImageSetValue::Option& option : options) {
        option.image = Resolve(*option.image, /*in_image_set=*/true);
      }
      return base::MakeRefCounted<CssImageSetValue>(std::move(options));
    }
    return base::WrapRefCounted(&value);
  }

  static bool NeedsResolution(const CssPrimitiveValue& value) {
    // An angle that is no calculation may still not be in degrees.
    return value.IsCalculated() || value.IsAngle() ||
           !value.IsComputationallyIndependent();
  }

  Value ResolveLength(Value value) const {
    const auto* const primitive = DynamicTo<CssPrimitiveValue>(value.get());
    if (!primitive || !NeedsResolution(*primitive)) {
      return value;
    }
    const CssToLengthConversionData& resolver = state_.LengthConversionData();
    return CssValueOfLength(ConvertToLength(*primitive, resolver),
                            resolver.zoom());
  }

  Primitive ResolveLength(const Primitive& value) const {
    const Value resolved = ResolveLength(Value(value));
    return base::WrapRefCounted(DynamicTo<CssPrimitiveValue>(resolved.get()));
  }

  Primitive ResolveAngle(const CssPrimitiveValue* value) const {
    if (!value || !NeedsResolution(*value)) {
      return base::WrapRefCounted(value);
    }
    const CssToLengthConversionData& resolver = state_.LengthConversionData();
    if (value->IsPercentage()) {
      return CssNumericLiteralValue::Create(ComputePercentage(*value, resolver),
                                            CssUnit::kPercentage);
    }
    const auto* const math = DynamicTo<CssMathFunctionValue>(value);
    if (math && math->Category() == CssCalcCategory::kPercentAngle) {
      return CssNumericLiteralValue::Create(
          ConvertToCalculationValue(*math, resolver)->Evaluate(360),
          CssUnit::kDegrees);
    }
    return CssNumericLiteralValue::Create(ComputeDegrees(*value, resolver),
                                          CssUnit::kDegrees);
  }

  // One axis of where a gradient's center is.
  Value ResolvePosition(const Value& value) const {
    if (!value) {
      return nullptr;
    }
    if (const auto* const keyword =
            DynamicTo<CssIdentifierValue>(value.get())) {
      switch (keyword->value_id()) {
        case CssValueId::kCenter:
          return computed_value_conversion::PercentageValue(50);
        case CssValueId::kLeft:
        case CssValueId::kTop:
          return computed_value_conversion::PercentageValue(0);
        case CssValueId::kRight:
        case CssValueId::kBottom:
          return computed_value_conversion::PercentageValue(100);
        default:
          return value;
      }
    }
    const auto* const pair = DynamicTo<CssValuePair>(value.get());
    const auto* const side =
        pair ? DynamicTo<CssIdentifierValue>(&pair->First()) : nullptr;
    const auto* const offset =
        pair ? DynamicTo<CssPrimitiveValue>(&pair->Second()) : nullptr;
    if (!side || !offset) {
      return ResolveLength(value);
    }
    if (side->value_id() == CssValueId::kRight ||
        side->value_id() == CssValueId::kBottom) {
      const CssToLengthConversionData& resolver = state_.LengthConversionData();
      return ResolveLength(CssValueOfLength(
          ConvertToLength(*offset, resolver).SubtractFromOneHundredPercent(),
          resolver.zoom()));
    }
    return ResolveLength(Value(offset));
  }

  CssPosition ResolvePosition(const CssPosition& position) const {
    return {.x = ResolvePosition(position.x), .y = ResolvePosition(position.y)};
  }

  Value ResolveColor(const CssValue* value) const {
    if (!value || CssColor::Is(*value)) {
      return base::WrapRefCounted(value);
    }
    return style_builder_converter::ConvertStyleColor(state_, *value)
        .ToCssValue();
  }

  std::vector<Stop> ResolveStops(std::vector<Stop> stops) const {
    for (Stop& stop : stops) {
      stop = {.offset = ResolveLength(stop.offset),
              .color = ResolveColor(stop.color.get())};
    }
    return stops;
  }

  // StyleCrossfadeImage::ComputeWeights() and ComputedCSSValue(): a calculated
  // one becomes a percentage, of which the other image has the rest.
  Primitive ResolveWeight(const CssPrimitiveValue& weight) const {
    if (!CssMathFunctionValue::Is(weight)) {
      return base::WrapRefCounted(&weight);
    }
    const CssToLengthConversionData& conversion = state_.LengthConversionData();
    const float share = static_cast<float>(
        weight.IsPercentage() ? ComputePercentage(weight, conversion) / 100
                              : ComputeNumber(weight, conversion));
    return CssNumericLiteralValue::Create(std::clamp(share * 100.0, 0.0, 100.0),
                                          CssUnit::kPercentage);
  }

  CssDeprecatedGradientValue::End ResolveEnd(
      const CssDeprecatedGradientValue::End& end) const {
    // Blink takes the points of a linear one for lengths, and looks for the
    // sides of the others, but the parser leaves none for either.
    return {.point = ResolvePosition(end.point),
            .radius = ResolveLength(end.radius)};
  }

  Value ResolveLinear(const CssLinearGradientValue& gradient) const {
    CssGradientValue::Common common = CommonOf(gradient);
    common.stops = ResolveStops(std::move(common.stops));
    CssLinearGradientValue::Direction direction = gradient.direction();
    direction.angle = ResolveAngle(direction.angle.get());
    return base::MakeRefCounted<CssLinearGradientValue>(
        gradient.IsPrefixed(), std::move(direction), std::move(common));
  }

  Value ResolveRadial(const CssRadialGradientValue& gradient) const {
    CssGradientValue::Common common = CommonOf(gradient);
    common.stops = ResolveStops(std::move(common.stops));
    CssRadialGradientValue::EndingShape shape = gradient.ending_shape();
    shape.size_x = ResolveLength(shape.size_x);
    shape.size_y = ResolveLength(shape.size_y);
    return base::MakeRefCounted<CssRadialGradientValue>(
        gradient.IsPrefixed(), std::move(shape),
        ResolvePosition(gradient.Center()), std::move(common));
  }

  StyleResolverState& state_;
};

// What getComputedStyle() makes of a value of a Resolver: the colors of the
// style, and URLs that are whole.
class ValueBuilder {
  STACK_ALLOCATED();

 public:
  explicit ValueBuilder(const ComputedStyle& style) : style_(style) {}

  Value Build(const CssValue& value) const {
    if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
      return base::MakeRefCounted<CssUriValue>(url->UrlData().MakeComputed());
    }
    if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
      std::vector<CssImageSetValue::Option> options = set->Options();
      for (CssImageSetValue::Option& option : options) {
        option.image = Build(*option.image);
        option.resolution = ComputedResolution(std::move(option.resolution));
      }
      return base::MakeRefCounted<CssImageSetValue>(std::move(options));
    }
    if (const auto* const image = DynamicTo<CssCrossfadeValue>(&value)) {
      return base::MakeRefCounted<CssCrossfadeValue>(
          image->syntax(), Build(image->FromImage()), Build(image->ToImage()),
          base::WrapRefCounted(&image->Percentage()));
    }
    if (const auto* const image = DynamicTo<CssColorImageValue>(&value)) {
      return base::MakeRefCounted<CssColorImageValue>(
          ComputedColor(image->color()));
    }
    if (const auto* const gradient =
            DynamicTo<CssDeprecatedGradientValue>(&value)) {
      return base::MakeRefCounted<CssDeprecatedGradientValue>(
          gradient->First(), gradient->Second(),
          ComputedStops(gradient->Stops()));
    }
    if (!CssGradientValue::Is(value)) {
      // paint(), and the none of a cross-fade().
      return base::WrapRefCounted(&value);
    }
    CssGradientValue::Common common =
        Resolver::CommonOf(static_cast<const CssGradientValue&>(value));
    common.stops = ComputedStops(std::move(common.stops));
    if (const auto* const linear = DynamicTo<CssLinearGradientValue>(&value)) {
      return base::MakeRefCounted<CssLinearGradientValue>(
          linear->IsPrefixed(), linear->direction(), std::move(common));
    }
    if (const auto* const radial = DynamicTo<CssRadialGradientValue>(&value)) {
      return base::MakeRefCounted<CssRadialGradientValue>(
          radial->IsPrefixed(), radial->ending_shape(), radial->Center(),
          std::move(common));
    }
    const auto& conic = To<CssConicGradientValue>(value);
    return base::MakeRefCounted<CssConicGradientValue>(
        base::WrapRefCounted(conic.FromAngle()), conic.Center(),
        std::move(common));
  }

 private:
  static Primitive ComputedResolution(Primitive resolution) {
    if (!resolution || !resolution->IsResolution()) {
      return resolution;
    }
    return CssNumericLiteralValue::Create(*resolution->GetValueIfKnown(),
                                          CssUnit::kDotsPerPixel);
  }

  Value ComputedColor(const CssValue& color) const {
    // Only a color that waits for currentcolor is not one yet, and nothing else
    // of it waits for anything.
    CssToLengthConversionData::Flags flags = 0;
    const CssToLengthConversionData resolver(
        style_, /*parent_style=*/nullptr, /*root_style=*/nullptr,
        CssToLengthConversionData::ViewportSize(), style_.EffectiveZoom(),
        flags, /*element=*/nullptr);
    const TextLinkColors text_link_colors;
    return computed_value_conversion::ValueOf(
        ResolveColorValue(color, {.length_resolver = resolver,
                                  .text_link_colors = text_link_colors,
                                  .is_dark = style_.DarkColorScheme()}),
        style_);
  }

  std::vector<Stop> ComputedStops(std::vector<Stop> stops) const {
    for (Stop& stop : stops) {
      if (stop.color) {
        stop.color = ComputedColor(*stop.color);
      }
    }
    return stops;
  }

  const ComputedStyle& style_;
};

}  // namespace

// static
scoped_refptr<const StyleImage> StyleImage::Create(StyleResolverState& state,
                                                   const CssValue& value) {
  if (IsNone(value)) {
    return nullptr;
  }
  return base::WrapRefCounted(new StyleImage(Resolver(state).Resolve(value)));
}

StyleImage::StyleImage(scoped_refptr<const CssValue> value)
    : value_(std::move(value)) {}

StyleImage::~StyleImage() = default;

bool StyleImage::operator==(const StyleImage& other) const {
  return *value_ == *other.value_;
}

scoped_refptr<const CssValue> StyleImage::ComputedValue(
    const ComputedStyle& style) const {
  return ValueBuilder(style).Build(*value_);
}

bool StyleImage::MayContainUrl() const {
  return CssUriValue::Is(*value_);
}

}  // namespace mitto
