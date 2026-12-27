// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2013 Apple Inc. All rights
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
// Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/style_builder_functions.tmpl
// Upstream: third_party/blink/renderer/core/css/css_border_image.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc
// Upstream: third_party/blink/renderer/core/style/nine_piece_image.cc

#include "mitto/style/nine_piece_image.h"

#include <cmath>
#include <utility>

#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/css/css_border_image_slice_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using computed_value_conversion::KeywordValue;

Length ConvertSliceSide(StyleResolverState& state, const CssValue& value) {
  const auto& primitive = To<CssPrimitiveValue>(value);
  const CssToLengthConversionData& resolver = state.LengthConversionData();
  if (primitive.IsPercentage()) {
    return ConvertToLength(primitive, resolver);
  }
  return Length::Fixed(
      static_cast<float>(std::round(ComputeNumber(primitive, resolver))));
}

NinePieceImage::Side ConvertQuadSide(StyleResolverState& state,
                                     const CssValue& value) {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  if (primitive && primitive->IsNumber()) {
    return ComputeNumber(*primitive, state.LengthConversionData());
  }
  return style_builder_converter::ConvertLengthOrAuto(state, value);
}

NinePieceImage::Sides ConvertQuad(StyleResolverState& state,
                                  const CssValue& value) {
  const auto* const quad = DynamicTo<CssQuadValue>(&value);
  if (!quad) {
    return NinePieceImage::Sides::All(Length::Auto());
  }
  return {.top = ConvertQuadSide(state, quad->Top()),
          .right = ConvertQuadSide(state, quad->Right()),
          .bottom = ConvertQuadSide(state, quad->Bottom()),
          .left = ConvertQuadSide(state, quad->Left())};
}

scoped_refptr<const CssValue> SliceValue(const Length& slice, float zoom) {
  if (slice.IsCalculated()) {
    return CssValueOfLength(slice, zoom);
  }
  return slice.IsPercent()
             ? CssNumericLiteralValue::Create(slice.Percent(),
                                              CssUnit::kPercentage)
             : CssNumericLiteralValue::Create(slice.Pixels(), CssUnit::kNumber);
}

scoped_refptr<const CssValue> SideValue(const NinePieceImage::Side& side,
                                        const ComputedStyle& style) {
  if (const double* const number = std::get_if<double>(&side)) {
    return CssNumericLiteralValue::Create(*number, CssUnit::kNumber);
  }
  return computed_value_conversion::ValueOf(std::get<Length>(side), style);
}

scoped_refptr<const CssQuadValue> QuadValue(const NinePieceImage::Sides& sides,
                                            const ComputedStyle& style) {
  return base::MakeRefCounted<CssQuadValue>(
      SideValue(sides.top, style), SideValue(sides.right, style),
      SideValue(sides.bottom, style), SideValue(sides.left, style),
      CssQuadValue::TypeForSerialization::kSerializeAsQuad);
}

// As Blink has it, light-dark() is none here.
bool IsImage(const CssValue& value) {
  return CssUriValue::Is(value) || CssGradientValue::Is(value) ||
         CssDeprecatedGradientValue::Is(value) ||
         CssColorImageValue::Is(value) || CssCrossfadeValue::Is(value) ||
         CssPaintValue::Is(value) || CssImageSetValue::Is(value);
}

}  // namespace

NinePieceImage::NinePieceImage(Type type) : type_(type) {
  SetInitial(Part::kSlice);
  SetInitial(Part::kWidth);
}

NinePieceImage::NinePieceImage(const NinePieceImage&) = default;
NinePieceImage::NinePieceImage(NinePieceImage&&) = default;
NinePieceImage& NinePieceImage::operator=(const NinePieceImage&) = default;
NinePieceImage& NinePieceImage::operator=(NinePieceImage&&) = default;
NinePieceImage::~NinePieceImage() = default;

bool NinePieceImage::operator==(const NinePieceImage& other) const {
  return type_ == other.type_ && fill_ == other.fill_ &&
         horizontal_rule_ == other.horizontal_rule_ &&
         vertical_rule_ == other.vertical_rule_ &&
         base::ValuesEquivalent(image_, other.image_) &&
         image_slices_ == other.image_slices_ &&
         border_slices_ == other.border_slices_ && outset_ == other.outset_;
}

void NinePieceImage::SetImage(scoped_refptr<const StyleImage> image) {
  image_ = std::move(image);
}

void NinePieceImage::SetImageSlices(LengthBox slices, bool fill) {
  image_slices_ = std::move(slices);
  fill_ = fill;
}

void NinePieceImage::SetInitial(Part part) {
  const bool is_mask = type_ == Type::kMask;
  switch (part) {
    case Part::kOutset:
      outset_ = Sides::All(0.0);
      return;
    case Part::kRepeat:
      horizontal_rule_ = CssValueId::kStretch;
      vertical_rule_ = CssValueId::kStretch;
      return;
    case Part::kSlice:
      image_slices_ =
          is_mask ? LengthBox(Length::Fixed(0), Length::Fixed(0),
                              Length::Fixed(0), Length::Fixed(0))
                  : LengthBox(Length::Percent(100), Length::Percent(100),
                              Length::Percent(100), Length::Percent(100));
      fill_ = is_mask;
      return;
    case Part::kWidth:
      border_slices_ = Sides::All(is_mask ? Side(Length::Auto()) : Side(1.0));
      return;
  }
  NOTREACHED();
}

void NinePieceImage::Inherit(Part part, const NinePieceImage& parent) {
  switch (part) {
    case Part::kOutset:
      outset_ = parent.outset_;
      return;
    case Part::kRepeat:
      horizontal_rule_ = parent.horizontal_rule_;
      vertical_rule_ = parent.vertical_rule_;
      return;
    case Part::kSlice:
      image_slices_ = parent.image_slices_;
      fill_ = parent.fill_;
      return;
    case Part::kWidth:
      border_slices_ = parent.border_slices_;
      return;
  }
  NOTREACHED();
}

void NinePieceImage::SetValue(Part part,
                              StyleResolverState& state,
                              const CssValue& value) {
  switch (part) {
    case Part::kOutset:
      outset_ = ConvertQuad(state, value);
      return;
    case Part::kRepeat: {
      const auto* const pair = DynamicTo<CssValuePair>(&value);
      const CssValue& horizontal = pair ? pair->First() : value;
      const CssValue& vertical = pair ? pair->Second() : value;
      horizontal_rule_ = To<CssIdentifierValue>(horizontal).value_id();
      vertical_rule_ = To<CssIdentifierValue>(vertical).value_id();
      return;
    }
    case Part::kSlice: {
      // As Blink's MapNinePieceImageSlice(), which keeps the slices for a value
      // of another kind, such as the number that set() of the Typed OM gives.
      const auto* const slice = DynamicTo<CssBorderImageSliceValue>(&value);
      if (!slice) {
        return;
      }
      image_slices_ =
          LengthBox(ConvertSliceSide(state, slice->Slices().Top()),
                    ConvertSliceSide(state, slice->Slices().Right()),
                    ConvertSliceSide(state, slice->Slices().Bottom()),
                    ConvertSliceSide(state, slice->Slices().Left()));
      fill_ = slice->Fill();
      return;
    }
    case Part::kWidth:
      border_slices_ = ConvertQuad(state, value);
      return;
  }
  NOTREACHED();
}

void NinePieceImage::SetWholeValue(StyleResolverState& state,
                                   const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return;
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    if (IsImage(*item)) {
      SetImage(StyleImage::Create(state, *item));
    } else if (CssBorderImageSliceValue::Is(*item)) {
      SetValue(Part::kSlice, state, *item);
    } else if (const auto* const parts = DynamicTo<CssValueList>(item.get())) {
      if (parts->size() > 0 && CssBorderImageSliceValue::Is(parts->Item(0))) {
        SetValue(Part::kSlice, state, parts->Item(0));
      }
      if (parts->size() > 1) {
        SetValue(Part::kWidth, state, parts->Item(1));
      }
      if (parts->size() > 2) {
        SetValue(Part::kOutset, state, parts->Item(2));
      }
    } else if (CssValuePair::Is(*item)) {
      SetValue(Part::kRepeat, state, *item);
    }
  }
}

scoped_refptr<const CssValue> NinePieceImage::PartValue(
    Part part,
    const ComputedStyle& style) const {
  switch (part) {
    case Part::kOutset:
      return QuadValue(outset_, style);
    case Part::kRepeat:
      return base::MakeRefCounted<CssValuePair>(
          KeywordValue(horizontal_rule_), KeywordValue(vertical_rule_),
          CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
    case Part::kSlice: {
      const float zoom = style.EffectiveZoom();
      return base::MakeRefCounted<CssBorderImageSliceValue>(
          base::MakeRefCounted<CssQuadValue>(
              SliceValue(image_slices_.Top(), zoom),
              SliceValue(image_slices_.Right(), zoom),
              SliceValue(image_slices_.Bottom(), zoom),
              SliceValue(image_slices_.Left(), zoom),
              CssQuadValue::TypeForSerialization::kSerializeAsQuad),
          fill_);
    }
    case Part::kWidth:
      return QuadValue(border_slices_, style);
  }
  NOTREACHED();
}

scoped_refptr<const CssValue> NinePieceImage::WholeValue(
    const ComputedStyle& style) const {
  if (!image_) {
    return KeywordValue(CssValueId::kNone);
  }
  return computed_value_conversion::SpaceSeparated(
      {image_->ComputedValue(style),
       base::MakeRefCounted<CssValueList>(
           CssValueList::Separator::kSlash,
           CssValueList::Values{PartValue(Part::kSlice, style),
                                PartValue(Part::kWidth, style),
                                PartValue(Part::kOutset, style)}),
       PartValue(Part::kRepeat, style)});
}

}  // namespace mitto
