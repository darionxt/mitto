// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of a computed style's backgrounds, masks, border images, filters,
// shapes, transforms, cursors, generated content and SVG's paint, as
// getComputedStyle() shows them.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#ifndef MITTO_STYLE_COMPUTED_VALUE_PAINT_H_
#define MITTO_STYLE_COMPUTED_VALUE_PAINT_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/transform_operations.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

class ComputedStyle;
class ContentData;
class LengthPoint;
class NinePieceImage;
class StyleImage;

namespace computed_value_conversion {

// A value that the style holds as it is, or none.
scoped_refptr<const CssValue> ValueOf(const CssValue* value,
                                      const ComputedStyle& style);
// A value that the font holds as it is, or `normal`.
scoped_refptr<const CssValue> ValueOf(
    const StyleFontDescription::ComputedValue& value,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleImage* image,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const NinePieceImage& image,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const ContentData* content,
                                      const ComputedStyle& style);

// The part of each layer that `property` sets.
scoped_refptr<const CssValue> LayersValue(const FillLayers& layers,
                                          FillLayer::Property property,
                                          const ComputedStyle& style);
// The same for the layers alone that have a value of their own, and do not
// repeat that of another.
scoped_refptr<const CssValue> OwnLayersValue(const FillLayers& layers,
                                             FillLayer::Property property,
                                             const ComputedStyle& style);
// The two axes of each layer's position.
scoped_refptr<const CssValue> LayerPositionsValue(const FillLayers& layers,
                                                  const ComputedStyle& style);

// Where Length::Auto() stands for auto and Length::None() for normal.
scoped_refptr<const CssValue> ValueOf(const LengthPoint& point,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TransformOrigin& origin,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleOffsetRotation& rotation,
                                      const ComputedStyle& style);
// ComputedStyleUtils::ComputedTransformList(): the functions of `transform`,
// where one that is no function of CSS goes by a box of `box_size`.
scoped_refptr<const CssValue> ComputedTransformList(const ComputedStyle& style,
                                                    const gfx::SizeF& box_size);
// Of translate, rotate and scale.
scoped_refptr<const CssValue> ValueOf(const SharedTransformOperation* operation,
                                      const ComputedStyle& style);

scoped_refptr<const CssValue> ValueOf(const DynamicRangeLimit& limit,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const FilterOperations& filters,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(RespectImageOrientationEnum orientation,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const ShapeValue* shape,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleReflection* reflection,
                                      const ComputedStyle& style);

scoped_refptr<const CssValue> ValueOf(EPaintOrder order,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const SvgPaint& paint,
                                      const ComputedStyle& style);

}  // namespace computed_value_conversion

// The values of the shorthands that are more than a list of their longhands'.
namespace computed_value_functions {

scoped_refptr<const CssValue> ValueOfBackgroundShorthand(
    const ComputedStyle& style,
    CssValuePhase phase);
// Null if the three markers are not the same.
scoped_refptr<const CssValue> ValueOfMarkerShorthand(
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfMaskShorthand(const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfOffsetShorthand(
    const ComputedStyle& style);

}  // namespace computed_value_functions

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_VALUE_PAINT_H_
