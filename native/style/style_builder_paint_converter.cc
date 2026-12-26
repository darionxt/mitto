// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_axis_value.cc
// Upstream: third_party/blink/renderer/core/css/resolver/filter_operation_resolver.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc

#include "mitto/style/style_builder_paint_converter.h"

#include <algorithm>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/css/css_axis_value.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/basic_shape.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_image.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto::style_builder_converter {

namespace {

// kInvalid for a value that is no keyword.
CssValueId KeywordOf(const CssValue& value) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword ? keyword->value_id() : CssValueId::kInvalid;
}

scoped_refptr<const CssValue> SpaceSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// What a reference to an element keeps of `url`: the URL alone, and not how it
// is to be fetched.
CssUrlData ReferenceOf(const CssUriValue& url) {
  const CssUrlData computed = url.UrlData().MakeComputed();
  return CssUrlData(computed.UnresolvedUrl(), computed.ResolvedUrl(),
                    /*referrer=*/nullptr,
                    /*is_from_origin_clean_style_sheet=*/true,
                    CssUrlRequestModifiers());
}

// A shape of border-shape, and the box that it is in.
struct BoxedShape {
  scoped_refptr<const CssValue> shape;
  CssValueId box;

  scoped_refptr<const CssValue> Value(CssValueId initial_box) const {
    return box == initial_box
               ? shape
               : base::MakeRefCounted<CssValuePair>(
                     shape, base::MakeRefCounted<CssIdentifierValue>(box),
                     CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
  }
};

// Whether two computed shapes are one, as Blink compares the BasicShapes that
// it computes: a shape() by its parts, where its CSS value equals itself alone.
bool SameShape(const CssValue& shape, const CssValue& other) {
  const auto* const commands = DynamicTo<CssShapeValue>(&shape);
  const auto* const other_commands = DynamicTo<CssShapeValue>(&other);
  if (!commands || !other_commands) {
    return shape == other;
  }
  const auto same_point = [](const CssShapeCommand::ControlPoint& point,
                             const CssShapeCommand::ControlPoint& other_point) {
    return point.origin == other_point.origin &&
           base::ValuesEquivalent(point.point, other_point.point);
  };
  const auto same_command = [&](const CssShapeCommand& command,
                                const CssShapeCommand& other_command) {
    return command.type == other_command.type &&
           base::ValuesEquivalent(command.end_point, other_command.end_point) &&
           std::ranges::equal(command.control_points,
                              other_command.control_points, same_point) &&
           base::ValuesEquivalent(command.arc.angle, other_command.arc.angle) &&
           base::ValuesEquivalent(command.arc.radius,
                                  other_command.arc.radius) &&
           base::ValuesEquivalent(command.arc.added_radius,
                                  other_command.arc.added_radius) &&
           command.arc.is_large == other_command.arc.is_large &&
           command.arc.is_clockwise == other_command.arc.is_clockwise;
  };
  return commands->wind_rule() == other_commands->wind_rule() &&
         commands->Origin() == other_commands->Origin() &&
         std::ranges::equal(commands->Commands(), other_commands->Commands(),
                            same_command);
}

BoxedShape ConvertBoxedShape(StyleResolverState& state,
                             const CssValue& value,
                             CssValueId initial_box) {
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  return pair ? BoxedShape{.shape = ComputeBasicShape(state, pair->First()),
                           .box = KeywordOf(pair->Second())}
              : BoxedShape{.shape = ComputeBasicShape(state, value),
                           .box = initial_box};
}

// A list of a shape or of a url(), and of a box, without `initial_box`; or of
// the box alone.
scoped_refptr<const CssValue> ShapeListWithBox(StyleResolverState& state,
                                               const CssValueList& list,
                                               CssValueId initial_box) {
  const CssValue& first = list.Item(0);
  if (KeywordOf(first) != CssValueId::kInvalid) {
    return base::WrapRefCounted(&list);
  }
  CssValueList::Values values;
  if (const auto* const url = DynamicTo<CssUriValue>(&first)) {
    values.push_back(base::MakeRefCounted<CssUriValue>(ReferenceOf(*url)));
  } else {
    values.push_back(ComputeBasicShape(state, first));
  }
  if (list.size() == 2 && KeywordOf(list.Item(1)) != initial_box) {
    values.push_back(base::WrapRefCounted(&list.Item(1)));
  }
  return SpaceSeparated(std::move(values));
}

double NumberAt(StyleResolverState& state,
                const CssValueList& list,
                size_t index) {
  return ComputeNumber(To<CssPrimitiveValue>(list.Item(index)),
                       state.LengthConversionData());
}

FilterOperation ConvertFilter(StyleResolverState& state,
                              const CssFunctionValue& filter) {
  const CssValueId function = filter.FunctionType();
  const CssToLengthConversionData& conversion = state.LengthConversionData();
  const CssPrimitiveValue* const argument =
      filter.size() ? DynamicTo<CssPrimitiveValue>(&filter.First()) : nullptr;
  switch (function) {
    case CssValueId::kBlur:
      return FilterOperation(
          function,
          argument ? ConvertToLength(*argument, conversion) : Length::Fixed(0));
    case CssValueId::kDropShadow:
      return FilterOperation(
          function, ConvertShadow(state, To<CssShadowValue>(filter.Item(0))));
    case CssValueId::kHueRotate:
      return FilterOperation(
          function, argument ? ComputeDegrees(*argument, conversion) : 0.0);
    default:
      break;
  }
  double amount = 1;
  if (argument) {
    amount = argument->IsPercentage()
                 ? ComputePercentage(*argument, conversion) / 100
                 : ComputeNumber(*argument, conversion);
  }
  const bool is_proportion =
      function == CssValueId::kGrayscale || function == CssValueId::kInvert ||
      function == CssValueId::kOpacity || function == CssValueId::kSepia;
  return FilterOperation(function,
                         is_proportion ? std::clamp(amount, 0.0, 1.0) : amount);
}

// CSSAxisValue::ComputeAxis(). A calculation may come to the axis of x, y or z.
gfx::Vector3dF ComputeAxis(const CssAxisValue::Vector& vector,
                           const CssToLengthConversionData& conversion) {
  double x = ComputeNumber(*vector[0], conversion);
  double y = ComputeNumber(*vector[1], conversion);
  double z = ComputeNumber(*vector[2], conversion);
  if (x > 0 && y == 0 && z == 0) {
    x = 1;
  } else if (x == 0 && y > 0 && z == 0) {
    y = 1;
  } else if (x == 0 && y == 0 && z > 0) {
    z = 1;
  }
  return gfx::Vector3dF(ClampToFloat(x), ClampToFloat(y), ClampToFloat(z));
}

}  // namespace

LengthPoint ConvertPosition(StyleResolverState& state, const CssValue& value) {
  const auto& pair = To<CssValuePair>(value);
  return LengthPoint(ConvertPositionLength(state, pair.First()),
                     ConvertPositionLength(state, pair.Second()));
}

LengthPoint ConvertPositionOrAuto(StyleResolverState& state,
                                  const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kAuto) {
    return LengthPoint(Length::Auto(), Length::Auto());
  }
  return ConvertPosition(state, value);
}

LengthPoint ConvertOffsetPosition(StyleResolverState& state,
                                  const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNormal) {
    return LengthPoint(Length::None(), Length::None());
  }
  return ConvertPositionOrAuto(state, value);
}

scoped_refptr<const CssValue> ConvertBorderShape(StyleResolverState& state,
                                                 const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return nullptr;
  }
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return ConvertBoxedShape(state, value, CssValueId::kHalfBorderBox)
        .Value(CssValueId::kHalfBorderBox);
  }
  DCHECK_EQ(list->size(), 2u);
  const BoxedShape outer =
      ConvertBoxedShape(state, list->Item(0), CssValueId::kBorderBox);
  const BoxedShape inner =
      ConvertBoxedShape(state, list->Item(1), CssValueId::kPaddingBox);
  // StyleBorderShape::HasSeparateInnerShape()
  if (SameShape(*outer.shape, *inner.shape) && outer.box == inner.box) {
    return outer.Value(CssValueId::kHalfBorderBox);
  }
  return SpaceSeparated({outer.Value(CssValueId::kBorderBox),
                         inner.Value(CssValueId::kPaddingBox)});
}

scoped_refptr<const CssValue> ConvertClipPath(StyleResolverState& state,
                                              const CssValue& value) {
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    return ShapeListWithBox(state, *list, CssValueId::kBorderBox);
  }
  return ConvertElementReference(state, value);
}

scoped_refptr<const CssValue> ConvertObjectViewBox(StyleResolverState& state,
                                                   const CssValue& value) {
  // inset(), rect() and xywh() share the one class.
  return DynamicTo<CssRectangleValue>(&value) ? ComputeBasicShape(state, value)
                                              : nullptr;
}

scoped_refptr<const CssValue> ConvertOffsetPath(StyleResolverState& state,
                                                const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  return list ? ShapeListWithBox(state, *list, CssValueId::kBorderBox)
              : nullptr;
}

scoped_refptr<const CssValue> ConvertPathOrNone(StyleResolverState& state,
                                                const CssValue& value) {
  return KeywordOf(value) == CssValueId::kNone
             ? nullptr
             : ComputeBasicShape(state, value);
}

scoped_refptr<const ShapeValue> ConvertShapeValue(StyleResolverState& state,
                                                  const CssValue& value) {
  // As Blink's, which takes any keyword for none: a box alone too, which
  // getComputedStyle() gives as its keyword, so inherit at another zoom leaves
  // an element no shape where its parent has a box alone.
  if (CssIdentifierValue::Is(value)) {
    return nullptr;
  }
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return base::MakeRefCounted<ShapeValue>(StyleImage::Create(state, value));
  }
  // The shape comes first, whichever the page has first. Layout takes the
  // shape's lengths times the zoom, which are the same at a zoom of 1.
  const bool is_zoomed = state.LengthConversionData().zoom() != 1;
  CssValueList::Values values;
  CssValueList::Values zoomed_values;
  for (const scoped_refptr<const CssValue>& item : *list) {
    if (IsBasicShape(*item)) {
      values.push_back(ComputeBasicShape(state, *item));
      zoomed_values.push_back(is_zoomed ? ComputeZoomedBasicShape(state, *item)
                                        : values.back());
    }
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    const CssValueId box = KeywordOf(*item);
    if (box != CssValueId::kInvalid &&
        (values.empty() || box != CssValueId::kMarginBox)) {
      values.push_back(item);
      zoomed_values.push_back(item);
    }
  }
  if (values.size() == 1) {
    return base::MakeRefCounted<ShapeValue>(std::move(values[0]),
                                            std::move(zoomed_values[0]));
  }
  scoped_refptr<const CssValue> shape = SpaceSeparated(std::move(values));
  scoped_refptr<const CssValue> zoomed_shape =
      is_zoomed ? SpaceSeparated(std::move(zoomed_values)) : shape;
  return base::MakeRefCounted<ShapeValue>(std::move(shape),
                                          std::move(zoomed_shape));
}

StyleOffsetRotation ConvertOffsetRotate(StyleResolverState& state,
                                        const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    DCHECK(KeywordOf(value) == CssValueId::kAuto);
    return StyleOffsetRotation();
  }
  StyleOffsetRotation result{.is_auto = false};
  for (const scoped_refptr<const CssValue>& item : *list) {
    switch (KeywordOf(*item)) {
      case CssValueId::kAuto:
        result.is_auto = true;
        break;
      case CssValueId::kReverse:
        result.is_auto = true;
        result.angle = ClampToFloat(result.angle + 180.0);
        break;
      default:
        result.angle = ClampToFloat(
            result.angle + ComputeDegrees(To<CssPrimitiveValue>(*item),
                                          state.LengthConversionData()));
    }
  }
  return result;
}

float ConvertPerspective(StyleResolverState& state, const CssValue& value) {
  return KeywordOf(value) == CssValueId::kNone
             ? -1
             : std::max(ConvertComputedLength<float>(state, value), 0.0f);
}

scoped_refptr<const SharedTransformOperation> ConvertRotate(
    StyleResolverState& state,
    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return nullptr;
  }
  const CssToLengthConversionData& conversion = state.LengthConversionData();
  const auto& list = To<CssValueList>(value);
  TransformOperation::Rotate rotation;
  if (list.size() == 2) {
    rotation.axis =
        ComputeAxis(To<CssAxisValue>(list.Item(0)).vector(), conversion);
  }
  rotation.angle =
      ComputeDegrees(To<CssPrimitiveValue>(list.Last()), conversion);
  return base::MakeRefCounted<SharedTransformOperation>(
      TransformOperation(CssValueId::kRotate3d, rotation));
}

scoped_refptr<const SharedTransformOperation> ConvertScale(
    StyleResolverState& state,
    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return nullptr;
  }
  const auto& list = To<CssValueList>(value);
  TransformOperation::Scale scale;
  scale.x = NumberAt(state, list, 0);
  scale.y = list.size() >= 2 ? NumberAt(state, list, 1) : scale.x;
  if (list.size() == 3) {
    scale.z = NumberAt(state, list, 2);
  }
  return base::MakeRefCounted<SharedTransformOperation>(
      TransformOperation(CssValueId::kScale3d, scale));
}

TransformOperations ConvertTransformOperations(StyleResolverState& state,
                                               const CssValue& value) {
  return CreateTransformOperations(value, state.LengthConversionData());
}

TransformOrigin ConvertTransformOrigin(StyleResolverState& state,
                                       const CssValue& value) {
  const auto& list = To<CssValueList>(value);
  DCHECK_GE(list.size(), 2u);
  return {.x = ConvertPositionLength(state, list.Item(0)),
          .y = ConvertPositionLength(state, list.Item(1)),
          .z = list.size() == 3
                   ? ConvertComputedLength<float>(state, list.Item(2))
                   : 0};
}

scoped_refptr<const SharedTransformOperation> ConvertTranslate(
    StyleResolverState& state,
    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return nullptr;
  }
  const auto& list = To<CssValueList>(value);
  TransformOperation::Translate translation;
  translation.x = ConvertLength(state, list.Item(0));
  if (list.size() >= 2) {
    translation.y = ConvertLength(state, list.Item(1));
  }
  if (list.size() == 3) {
    translation.z = ComputeLength<double>(To<CssPrimitiveValue>(list.Item(2)),
                                          state.LengthConversionData());
  }
  return base::MakeRefCounted<SharedTransformOperation>(
      TransformOperation(CssValueId::kTranslate3d, translation));
}

scoped_refptr<const StyleReflection> ConvertBoxReflect(
    StyleResolverState& state,
    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return nullptr;
  }
  const auto& reflection = To<CssReflectValue>(value);
  NinePieceImage mask(NinePieceImage::Type::kMask);
  if (reflection.Mask()) {
    mask.SetWholeValue(state, *reflection.Mask());
  }
  return base::MakeRefCounted<StyleReflection>(
      reflection.Direction(),
      ConvertToLength(reflection.Offset(), state.LengthConversionData()),
      std::move(mask));
}

DynamicRangeLimit ConvertDynamicRangeLimit(StyleResolverState& state,
                                           const CssValue& value) {
  const auto* const mix = DynamicTo<CssDynamicRangeLimitMixValue>(&value);
  if (!mix) {
    switch (KeywordOf(value)) {
      case CssValueId::kConstrained:
        return {.constrained_mix = 1};
      case CssValueId::kStandard:
        return {.standard_mix = 1};
      default:
        return DynamicRangeLimit();
    }
  }
  DynamicRangeLimit sum;
  float fraction_sum = 0;
  for (const CssDynamicRangeLimitMixValue::Part& part : mix->Parts()) {
    const DynamicRangeLimit limit =
        ConvertDynamicRangeLimit(state, *part.limit);
    const float fraction =
        0.01f * std::clamp(ClampToFloat(ComputePercentage(
                               *part.percentage, state.LengthConversionData())),
                           0.0f, 100.0f);
    fraction_sum += fraction;
    sum.standard_mix += fraction * limit.standard_mix;
    sum.constrained_mix += fraction * limit.constrained_mix;
  }
  if (fraction_sum == 0) {
    return DynamicRangeLimit();
  }
  return {.standard_mix = sum.standard_mix / fraction_sum,
          .constrained_mix = sum.constrained_mix / fraction_sum};
}

FilterOperations ConvertFilterOperations(StyleResolverState& state,
                                         const CssValue& value) {
  FilterOperations operations;
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    DCHECK(KeywordOf(value) == CssValueId::kNone);
    return operations;
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    if (const auto* const url = DynamicTo<CssUriValue>(item.get())) {
      operations.emplace_back(CssValueId::kInvalid, ReferenceOf(*url));
      operations.back().source = url;
    } else {
      operations.push_back(ConvertFilter(state, To<CssFunctionValue>(*item)));
    }
  }
  return operations;
}

RespectImageOrientationEnum ConvertImageOrientation(StyleResolverState& state,
                                                    const CssValue& value) {
  return KeywordOf(value) == CssValueId::kNone ? kDoNotRespectImageOrientation
                                               : kRespectImageOrientation;
}

scoped_refptr<const CssValue> ConvertElementReference(StyleResolverState& state,
                                                      const CssValue& value) {
  return KeywordOf(value) == CssValueId::kNone
             ? nullptr
             : base::MakeRefCounted<CssUriValue>(
                   ReferenceOf(To<CssUriValue>(value)));
}

EPaintOrder ConvertPaintOrder(StyleResolverState& state,
                              const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return kPaintOrderNormal;
  }
  // A second keyword is there only if it is not the one that would follow.
  const bool has_second = list->size() > 1;
  switch (KeywordOf(list->Item(0))) {
    case CssValueId::kFill:
      return has_second ? kPaintOrderFillMarkersStroke
                        : kPaintOrderFillStrokeMarkers;
    case CssValueId::kMarkers:
      return has_second ? kPaintOrderMarkersStrokeFill
                        : kPaintOrderMarkersFillStroke;
    case CssValueId::kStroke:
      return has_second ? kPaintOrderStrokeMarkersFill
                        : kPaintOrderStrokeFillMarkers;
    default:
      NOTREACHED();
  }
}

scoped_refptr<const CssValue> ConvertStrokeDasharray(StyleResolverState& state,
                                                     const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return nullptr;
  }
  CssValueList::Values dashes;
  for (const scoped_refptr<const CssValue>& item : *list) {
    dashes.push_back(CssValueOfLength(ConvertLength(state, *item),
                                      state.LengthConversionData().zoom()));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(dashes));
}

SvgPaint ConvertSVGPaint(StyleResolverState& state, const CssValue& value) {
  if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
    SvgPaint paint;
    paint.type = SvgPaint::Type::kUrl;
    paint.url = ReferenceOf(*url);
    return paint;
  }
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    DCHECK_EQ(list->size(), 2u);
    SvgPaint paint = ConvertSVGPaint(state, list->Item(1));
    paint.type = paint.type == SvgPaint::Type::kNone
                     ? SvgPaint::Type::kUrlNone
                     : SvgPaint::Type::kUrlColor;
    paint.url = ReferenceOf(To<CssUriValue>(list->Item(0)));
    return paint;
  }
  SvgPaint paint;
  switch (KeywordOf(value)) {
    case CssValueId::kNone:
      return paint;
    case CssValueId::kContextFill:
      paint.type = SvgPaint::Type::kContextFill;
      return paint;
    case CssValueId::kContextStroke:
      paint.type = SvgPaint::Type::kContextStroke;
      return paint;
    default:
      return SvgPaint(ConvertStyleColor(state, value));
  }
}

Length ConvertUnzoomedLength(StyleResolverState& state, const CssValue& value) {
  return ConvertToLength(To<CssPrimitiveValue>(value),
                         state.UnzoomedLengthConversionData());
}

}  // namespace mitto::style_builder_converter
