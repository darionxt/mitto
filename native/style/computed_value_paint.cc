// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include "mitto/style/computed_value_paint.h"

#include <array>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/computed_value_functions.h"
#include "mitto/css/css_axis_value.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/basic_shape.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/content_data.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/style_image.h"

namespace mitto {

namespace computed_value_conversion {

namespace {

using Policy = CssValuePair::IdenticalValuesPolicy;
using Property = FillLayer::Property;
using Values = CssValueList::Values;

scoped_refptr<const CssValue> None() {
  return KeywordValue(CssValueId::kNone);
}

scoped_refptr<const CssValue> Pair(scoped_refptr<const CssValue> first,
                                   scoped_refptr<const CssValue> second) {
  return base::MakeRefCounted<CssValuePair>(std::move(first), std::move(second),
                                            Policy::kKeepIdenticalValues);
}

scoped_refptr<const CssValue> Degrees(double angle) {
  return CssNumericLiteralValue::Create(angle, CssUnit::kDegrees);
}

scoped_refptr<const CssValue> PositionValue(const FillLayer::Position& position,
                                            const ComputedStyle& style) {
  return ValueOf(position.is_from_far_edge
                     ? position.offset.SubtractFromOneHundredPercent()
                     : position.offset,
                 style);
}

scoped_refptr<const CssValue> SizeValue(const FillLayer::Size& size,
                                        const ComputedStyle& style) {
  if (size.keyword != CssValueId::kInvalid) {
    return KeywordValue(size.keyword);
  }
  if (size.lengths.Width().IsAuto() && size.lengths.Height().IsAuto()) {
    return AutoValue();
  }
  return Pair(ValueOf(size.lengths.Width(), style),
              ValueOf(size.lengths.Height(), style));
}

scoped_refptr<const CssValue> LayerValue(const FillLayer& layer,
                                         Property property,
                                         const ComputedStyle& style) {
  switch (property) {
    case Property::kAttachment:
      return KeywordValue(layer.attachment);
    case Property::kBlendMode:
      return KeywordValue(layer.blend_mode);
    case Property::kClip:
      return layer.clips_to_text_too ? Pair(KeywordValue(layer.clip),
                                            KeywordValue(CssValueId::kText))
                                     : KeywordValue(layer.clip);
    case Property::kCompositingOperator:
      return KeywordValue(layer.compositing_operator);
    case Property::kImage:
      return ValueOf(layer.image.get(), style);
    case Property::kMaskMode:
      return KeywordValue(layer.mask_mode);
    case Property::kOrigin:
      return KeywordValue(layer.origin);
    case Property::kPositionX:
      return PositionValue(layer.position_x, style);
    case Property::kPositionY:
      return PositionValue(layer.position_y, style);
    case Property::kRepeat:
      return base::MakeRefCounted<CssRepeatStyleValue>(layer.repeat.x,
                                                       layer.repeat.y);
    case Property::kSize:
      return SizeValue(layer.size, style);
  }
}

// ComputedStyleUtils::CreatePositionListForLayer(), which takes an edge that
// the layer repeats from another for the near one.
scoped_refptr<const CssValue> LayerPositionValue(const FillLayer& layer,
                                                 const ComputedStyle& style) {
  const auto value_of = [&](const FillLayer::Position& position) {
    return position.has_edge ? PositionValue(position, style)
                             : ValueOf(position.offset, style);
  };
  return SpaceSeparated(
      {value_of(layer.position_x), value_of(layer.position_y)});
}

scoped_refptr<const CssValue> SlashSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSlash,
                                            std::move(values));
}

scoped_refptr<const CssValue> UrlValue(const CssUrlData& url) {
  return base::MakeRefCounted<CssUriValue>(url);
}

scoped_refptr<const CssValue> FilterValue(const FilterOperation& filter,
                                          const ComputedStyle& style) {
  scoped_refptr<const CssValue> argument;
  if (const auto* const url = std::get_if<CssUrlData>(&filter.value)) {
    return UrlValue(*url);
  }
  if (const auto* const amount = std::get_if<double>(&filter.value)) {
    argument = filter.function == CssValueId::kHueRotate ? Degrees(*amount)
                                                         : NumberValue(*amount);
  } else if (const auto* const radius = std::get_if<Length>(&filter.value)) {
    argument = ValueOf(*radius, style);
  } else {
    const ShadowData& shadow = std::get<ShadowData>(filter.value);
    argument = base::MakeRefCounted<CssShadowValue>(
        CssShadowValue::Parts{.x = PixelValue(shadow.offset.x(), style),
                              .y = PixelValue(shadow.offset.y(), style),
                              .blur = PixelValue(shadow.blur, style),
                              .color = ValueOf(shadow.color, style)});
  }
  return base::MakeRefCounted<CssFunctionValue>(filter.function,
                                                CssValueList::Separator::kComma,
                                                Values{std::move(argument)});
}

// Turns an axis of x, y or z that points the other way around, and says if it
// did.
bool CanonicalizeAxis(gfx::Vector3dF& axis) {
  if (axis.x() < 0 && axis.y() == 0 && axis.z() == 0) {
    axis = {1, 0, 0};
    return true;
  }
  if (axis.x() == 0 && axis.y() < 0 && axis.z() == 0) {
    axis = {0, 1, 0};
    return true;
  }
  if (axis.x() == 0 && axis.y() == 0 && axis.z() < 0) {
    axis = {0, 0, 1};
    return true;
  }
  return false;
}

scoped_refptr<const CssValue> RotateValue(
    const TransformOperation::Rotate& rotation) {
  gfx::Vector3dF axis = rotation.axis;
  const double angle =
      CanonicalizeAxis(axis) ? -rotation.angle : rotation.angle;
  Values values;
  if (axis != gfx::Vector3dF(0, 0, 1)) {
    values.push_back(base::MakeRefCounted<CssAxisValue>(CssAxisValue::Vector{
        NumberValue(axis.x()), NumberValue(axis.y()), NumberValue(axis.z())}));
  }
  values.push_back(Degrees(angle));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ScaleValue(
    const TransformOperation::Scale& scale) {
  Values values = {NumberValue(scale.x)};
  if (scale.z != 1 || scale.x != scale.y) {
    values.push_back(NumberValue(scale.y));
  }
  if (scale.z != 1) {
    values.push_back(NumberValue(scale.z));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> TranslateValue(
    const TransformOperation::Translate& translation,
    const ComputedStyle& style) {
  Values values = {ValueOf(translation.x, style)};
  if (!translation.y.IsZero() || translation.y.HasPercent() ||
      translation.z != 0) {
    values.push_back(ValueOf(translation.y, style));
  }
  if (translation.z != 0) {
    values.push_back(PixelValue(translation.z, style));
  }
  return SpaceSeparated(std::move(values));
}

// As DisplayStyle::ContentBehavesAsNormal() and ContentPreventsBoxGeneration().
CssValueId ContentKeyword(const ContentData* content, PseudoId pseudo_id) {
  if (content && !content->IsNone()) {
    return CssValueId::kInvalid;
  }
  switch (pseudo_id) {
    case kPseudoIdMarker:
      return content ? CssValueId::kNone : CssValueId::kNormal;
    case kPseudoIdCheckMark:
    case kPseudoIdBefore:
    case kPseudoIdAfter:
    case kPseudoIdExpandIcon:
    case kPseudoIdPickerIcon:
    case kPseudoIdInterestButton:
    case kPseudoIdScrollButtonBlockStart:
    case kPseudoIdScrollButtonInlineStart:
    case kPseudoIdScrollButtonInlineEnd:
    case kPseudoIdScrollButtonBlockEnd:
      return CssValueId::kNone;
    default:
      return CssValueId::kNormal;
  }
}

Values ContentItems(const ContentData::Items& items,
                    const ComputedStyle& style) {
  Values values;
  for (const ContentData::Item& item : items) {
    if (const auto* const text = std::get_if<std::u16string>(&item)) {
      values.push_back(base::MakeRefCounted<CssStringValue>(*text));
    } else if (const auto* const quote = std::get_if<CssValueId>(&item)) {
      values.push_back(KeywordValue(*quote));
    } else if (const auto* const image =
                   std::get_if<ContentData::Image>(&item)) {
      values.push_back((*image)->ComputedValue(style));
    } else {
      values.push_back(std::get<ContentData::Counter>(item));
    }
  }
  return values;
}

// https://drafts.fxtf.org/css-masking/#typedef-mask-layer
scoped_refptr<const CssValue> MaskLayerValue(const FillLayer& layer,
                                             const ComputedStyle& style) {
  Values values;
  if (layer.image) {
    values.push_back(layer.image->ComputedValue(style));
  }
  const bool has_size = layer.size != FillLayer::Size();
  if (layer.position_x.offset != FillLayer::Position().offset ||
      layer.position_y.offset != FillLayer::Position().offset || has_size) {
    Values position_and_size = {LayerPositionValue(layer, style)};
    if (has_size) {
      position_and_size.push_back(SizeValue(layer.size, style));
    }
    values.push_back(SlashSeparated(std::move(position_and_size)));
  }
  if (layer.repeat != FillLayer::Repeat()) {
    values.push_back(LayerValue(layer, Property::kRepeat, style));
  }
  // One box stands for both, and neither shows if both are border-box. One that
  // no-clip follows need not.
  const bool is_border_box = layer.origin == CssValueId::kBorderBox;
  if (layer.origin == layer.clip) {
    if (!is_border_box) {
      values.push_back(KeywordValue(layer.origin));
    }
  } else {
    if (!is_border_box || layer.clip != CssValueId::kNoClip) {
      values.push_back(KeywordValue(layer.origin));
    }
    values.push_back(KeywordValue(layer.clip));
  }
  if (layer.compositing_operator != CssValueId::kAdd) {
    values.push_back(KeywordValue(layer.compositing_operator));
  }
  if (layer.mask_mode != CssValueId::kMatchSource) {
    values.push_back(KeywordValue(layer.mask_mode));
  }
  return values.empty() ? None() : SpaceSeparated(std::move(values));
}

}  // namespace

scoped_refptr<const CssValue> ValueOf(const CssValue* value,
                                      const ComputedStyle& style) {
  return value ? base::WrapRefCounted(value) : None();
}

scoped_refptr<const CssValue> ValueOf(
    const StyleFontDescription::ComputedValue& value,
    const ComputedStyle& style) {
  if (!value.get()) {
    return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNormal);
  }
  return base::WrapRefCounted(value.get());
}

scoped_refptr<const CssValue> ValueOf(const StyleImage* image,
                                      const ComputedStyle& style) {
  return image ? image->ComputedValue(style) : None();
}

scoped_refptr<const CssValue> ValueOf(const NinePieceImage& image,
                                      const ComputedStyle& style) {
  return image.WholeValue(style);
}

scoped_refptr<const CssValue> ValueOf(const ContentData* content,
                                      const ComputedStyle& style) {
  const CssValueId keyword = ContentKeyword(content, style.StyleType());
  if (keyword != CssValueId::kInvalid) {
    return KeywordValue(keyword);
  }
  Values lists = {SpaceSeparated(ContentItems(content->GetItems(), style))};
  if (!content->AltItems().empty()) {
    lists.push_back(SpaceSeparated(ContentItems(content->AltItems(), style)));
  }
  return SlashSeparated(std::move(lists));
}

scoped_refptr<const CssValue> LayersValue(const FillLayers& layers,
                                          FillLayer::Property property,
                                          const ComputedStyle& style) {
  Values values;
  for (const FillLayer& layer : layers.Layers()) {
    values.push_back(LayerValue(layer, property, style));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> OwnLayersValue(const FillLayers& layers,
                                             FillLayer::Property property,
                                             const ComputedStyle& style) {
  Values values;
  for (const FillLayer& layer : layers.Layers()) {
    // The first one has the initial value where nothing gives it another.
    if (!values.empty() && !layer.set_properties.Has(property)) {
      break;
    }
    values.push_back(LayerValue(layer, property, style));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> LayerPositionsValue(const FillLayers& layers,
                                                  const ComputedStyle& style) {
  Values values;
  for (const FillLayer& layer : layers.Layers()) {
    values.push_back(LayerPositionValue(layer, style));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const LengthPoint& point,
                                      const ComputedStyle& style) {
  if (point.X().IsAuto()) {
    return AutoValue();
  }
  if (point.X().IsNone()) {
    return KeywordValue(CssValueId::kNormal);
  }
  return Pair(ValueOf(point.X(), style), ValueOf(point.Y(), style));
}

scoped_refptr<const CssValue> ValueOf(const TransformOrigin& origin,
                                      const ComputedStyle& style) {
  Values values = {ValueOf(origin.x, style), ValueOf(origin.y, style)};
  if (origin.z != 0) {
    values.push_back(PixelValue(origin.z, style));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const StyleOffsetRotation& rotation,
                                      const ComputedStyle& style) {
  return rotation.is_auto
             ? SpaceSeparated({AutoValue(), Degrees(rotation.angle)})
             : SpaceSeparated({Degrees(rotation.angle)});
}

scoped_refptr<const CssValue> ComputedTransformList(
    const ComputedStyle& style,
    const gfx::SizeF& box_size) {
  if (style.Transform().empty()) {
    return KeywordValue(CssValueId::kNone);
  }
  CssValueList::Values values;
  for (const TransformOperation& operation : style.Transform()) {
    values.push_back(operation.Value(style.EffectiveZoom(), box_size));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const SharedTransformOperation* operation,
                                      const ComputedStyle& style) {
  if (!operation) {
    return None();
  }
  const TransformOperation::Parts& parts = operation->data.parts;
  if (const auto* const rotation =
          std::get_if<TransformOperation::Rotate>(&parts)) {
    return RotateValue(*rotation);
  }
  if (const auto* const scale =
          std::get_if<TransformOperation::Scale>(&parts)) {
    return ScaleValue(*scale);
  }
  return TranslateValue(std::get<TransformOperation::Translate>(parts), style);
}

scoped_refptr<const CssValue> ValueOf(const DynamicRangeLimit& limit,
                                      const ComputedStyle& style) {
  struct Share {
    CssValueId keyword;
    float fraction;
  };
  const std::array<Share, 3> shares = {{
      {CssValueId::kStandard, limit.standard_mix},
      {CssValueId::kConstrained, limit.constrained_mix},
      {CssValueId::kNoLimit, 1 - limit.standard_mix - limit.constrained_mix},
  }};
  for (const Share& share : shares) {
    if (share.fraction == 1) {
      return KeywordValue(share.keyword);
    }
  }
  std::vector<CssDynamicRangeLimitMixValue::Part> parts;
  for (const Share& share : shares) {
    if (share.fraction != 0) {
      parts.push_back({.limit = KeywordValue(share.keyword),
                       .percentage = CssNumericLiteralValue::Create(
                           100 * share.fraction, CssUnit::kPercentage)});
    }
  }
  return base::MakeRefCounted<CssDynamicRangeLimitMixValue>(std::move(parts));
}

scoped_refptr<const CssValue> ValueOf(const FilterOperations& filters,
                                      const ComputedStyle& style) {
  if (filters.empty()) {
    return None();
  }
  Values values;
  for (const FilterOperation& filter : filters) {
    values.push_back(FilterValue(filter, style));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(RespectImageOrientationEnum orientation,
                                      const ComputedStyle& style) {
  return orientation == kRespectImageOrientation
             ? KeywordValue(CssValueId::kFromImage)
             : None();
}

scoped_refptr<const CssValue> ValueOf(const ShapeValue* shape,
                                      const ComputedStyle& style) {
  if (!shape || !shape->Shape()) {
    return ValueOf(shape ? shape->GetImage() : nullptr, style);
  }
  // As ComputedStyleUtils::ValueForShape(): a shape is a list, with its box
  // unless that is margin-box, and a box alone is its keyword.
  const CssValue& value = *shape->Shape();
  return IsBasicShape(value) ? SpaceSeparated({base::WrapRefCounted(&value)})
                             : base::WrapRefCounted(&value);
}

scoped_refptr<const CssValue> ValueOf(const StyleReflection* reflection,
                                      const ComputedStyle& style) {
  if (!reflection) {
    return None();
  }
  return base::MakeRefCounted<CssReflectValue>(
      reflection->Direction(),
      base::WrapRefCounted(&To<CssPrimitiveValue>(
          *CssValueOfLength(reflection->Offset(), style.EffectiveZoom()))),
      reflection->Mask().WholeValue(style));
}

scoped_refptr<const CssValue> ValueOf(EPaintOrder order,
                                      const ComputedStyle& style) {
  switch (order) {
    case kPaintOrderNormal:
      return KeywordValue(CssValueId::kNormal);
    case kPaintOrderFillStrokeMarkers:
      return SpaceSeparated({KeywordValue(CssValueId::kFill)});
    case kPaintOrderFillMarkersStroke:
      return SpaceSeparated({KeywordValue(CssValueId::kFill),
                             KeywordValue(CssValueId::kMarkers)});
    case kPaintOrderStrokeFillMarkers:
      return SpaceSeparated({KeywordValue(CssValueId::kStroke)});
    case kPaintOrderStrokeMarkersFill:
      return SpaceSeparated({KeywordValue(CssValueId::kStroke),
                             KeywordValue(CssValueId::kMarkers)});
    case kPaintOrderMarkersFillStroke:
      return SpaceSeparated({KeywordValue(CssValueId::kMarkers)});
    case kPaintOrderMarkersStrokeFill:
      return SpaceSeparated({KeywordValue(CssValueId::kMarkers),
                             KeywordValue(CssValueId::kStroke)});
  }
}

scoped_refptr<const CssValue> ValueOf(const SvgPaint& paint,
                                      const ComputedStyle& style) {
  switch (paint.type) {
    case SvgPaint::Type::kNone:
      return None();
    case SvgPaint::Type::kColor:
      return ValueOf(paint.color, style);
    case SvgPaint::Type::kUrl:
      return UrlValue(*paint.url);
    case SvgPaint::Type::kUrlNone:
      return SpaceSeparated({UrlValue(*paint.url), None()});
    case SvgPaint::Type::kUrlColor:
      return SpaceSeparated(
          {UrlValue(*paint.url), ValueOf(paint.color, style)});
    case SvgPaint::Type::kContextFill:
      return KeywordValue(CssValueId::kContextFill);
    case SvgPaint::Type::kContextStroke:
      return KeywordValue(CssValueId::kContextStroke);
  }
}

}  // namespace computed_value_conversion

namespace computed_value_functions {

using computed_value_conversion::AutoValue;
using computed_value_conversion::CommaSeparated;
using computed_value_conversion::ComputedTransformList;
using computed_value_conversion::KeywordValue;
using computed_value_conversion::LayerPositionValue;
using computed_value_conversion::LayerValue;
using computed_value_conversion::MaskLayerValue;
using computed_value_conversion::PixelValue;
using computed_value_conversion::SlashSeparated;
using computed_value_conversion::SpaceSeparated;
using computed_value_conversion::ValueOf;

scoped_refptr<const CssValue> ValueOfCursor(const ComputedStyle& style,
                                            CssValuePhase phase) {
  scoped_refptr<const CssValue> keyword = ValueOf(style.Cursor(), style);
  if (!style.Cursors()) {
    return keyword;
  }
  CssValueList::Values values;
  for (const CursorList::Cursor& cursor : style.Cursors()->Cursors()) {
    values.push_back(base::MakeRefCounted<CssCursorImageValue>(
        cursor.image->ComputedValue(style), cursor.hot_spot));
  }
  values.push_back(std::move(keyword));
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfPerspective(const ComputedStyle& style,
                                                 CssValuePhase phase) {
  return style.HasPerspective() ? PixelValue(style.Perspective(), style)
                                : KeywordValue(CssValueId::kNone);
}

scoped_refptr<const CssValue> ValueOfStrokeWidth(const ComputedStyle& style,
                                                 CssValuePhase phase) {
  return CssValueOfLength(style.StrokeWidth(), /*zoom=*/1);
}

scoped_refptr<const CssValue> ValueOfTransform(const ComputedStyle& style,
                                               CssValuePhase phase) {
  const TransformOperations& operations = style.Transform();
  if (operations.empty() || phase == CssValuePhase::kComputedValue) {
    return ComputedTransformList(style, gfx::SizeF());
  }
  // An element without a box resolves to none, which the caller knows of, and
  // one with a box by its size, which BoxUsedLengths::TransformValueOf() gives.
  // This is the matrix of an empty box.
  return SpaceSeparated(
      {MatrixValue(TransformOf(operations, gfx::SizeF()), style.EffectiveZoom(),
                   /*force_matrix3d=*/false)});
}

scoped_refptr<const CssValue> ValueOfBackgroundShorthand(
    const ComputedStyle& style,
    CssValuePhase phase) {
  const std::vector<FillLayer>& layers = style.BackgroundLayers().Layers();
  CssValueList::Values values;
  for (const FillLayer& layer : layers) {
    CssValueList::Values before_slash;
    if (&layer == &layers.back()) {
      before_slash.push_back(
          ComputedValue(CssPropertyId::kBackgroundColor, style, phase));
    }
    before_slash.push_back(ValueOf(layer.image.get(), style));
    before_slash.push_back(
        LayerValue(layer, FillLayer::Property::kRepeat, style));
    before_slash.push_back(KeywordValue(layer.attachment));
    before_slash.push_back(LayerPositionValue(layer, style));
    values.push_back(SlashSeparated(
        {SpaceSeparated(std::move(before_slash)),
         SpaceSeparated({LayerValue(layer, FillLayer::Property::kSize, style),
                         KeywordValue(layer.origin),
                         KeywordValue(layer.clip)})}));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfMarkerShorthand(
    const ComputedStyle& style) {
  scoped_refptr<const CssValue> start =
      ValueOf(style.MarkerStartResource(), style);
  return *start == *ValueOf(style.MarkerMidResource(), style) &&
                 *start == *ValueOf(style.MarkerEndResource(), style)
             ? start
             : nullptr;
}

scoped_refptr<const CssValue> ValueOfMaskShorthand(const ComputedStyle& style) {
  CssValueList::Values values;
  for (const FillLayer& layer : style.MaskLayers().Layers()) {
    values.push_back(MaskLayerValue(layer, style));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfOffsetShorthand(
    const ComputedStyle& style) {
  CssValueList::Values values;
  if (!style.OffsetPosition().X().IsNone()) {
    values.push_back(ValueOf(style.OffsetPosition(), style));
  }
  values.push_back(ValueOf(style.OffsetPath(), style));
  values.push_back(ValueOf(style.OffsetDistance(), style));
  values.push_back(ValueOf(style.OffsetRotate(), style));
  scoped_refptr<const CssValue> list = SpaceSeparated(std::move(values));
  return style.OffsetAnchor().X().IsAuto()
             ? list
             : SlashSeparated(
                   {std::move(list), ValueOf(style.OffsetAnchor(), style)});
}

}  // namespace computed_value_functions

}  // namespace mitto
