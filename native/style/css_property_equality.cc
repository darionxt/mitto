// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_property_equality.cc

#include "mitto/style/css_property_equality.h"

#include <stddef.h>

#include <algorithm>
#include <string>

#include "base/notreached.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/style_image.h"
#include "mitto/style/style_paint_types.h"

namespace mitto {

bool PropertiesEqual(const CssPropertyName& property,
                     const ComputedStyle& a,
                     const ComputedStyle& b) {
  if (!property.IsCustomProperty()) {
    return css_property_equality::LonghandsEqual(property.id(), a, b);
  }
  const std::u16string& name = property.custom_property_name();
  const CssValue* const a_value = a.GetVariableValue(name);
  const CssValue* const b_value = b.GetVariableValue(name);
  // Only a registered one has a value beside its text.
  return a_value || b_value ? base::ValuesEquivalent(a_value, b_value)
                            : base::ValuesEquivalent(a.GetVariableData(name),
                                                     b.GetVariableData(name));
}

namespace css_property_equality {

namespace {

bool IsSameLayer(const FillLayer& a,
                 const FillLayer& b,
                 FillLayer::Property property) {
  switch (property) {
    case FillLayer::Property::kAttachment:
      return a.attachment == b.attachment;
    case FillLayer::Property::kBlendMode:
      return a.blend_mode == b.blend_mode;
    case FillLayer::Property::kClip:
      return a.clip == b.clip && a.clips_to_text_too == b.clips_to_text_too;
    case FillLayer::Property::kCompositingOperator:
      return a.compositing_operator == b.compositing_operator;
    case FillLayer::Property::kImage:
      return base::ValuesEquivalent(a.image, b.image);
    case FillLayer::Property::kMaskMode:
      return a.mask_mode == b.mask_mode;
    case FillLayer::Property::kOrigin:
      return a.origin == b.origin;
    case FillLayer::Property::kPositionX:
      return a.position_x.offset == b.position_x.offset &&
             a.position_x.is_from_far_edge == b.position_x.is_from_far_edge;
    case FillLayer::Property::kPositionY:
      return a.position_y.offset == b.position_y.offset &&
             a.position_y.is_from_far_edge == b.position_y.is_from_far_edge;
    case FillLayer::Property::kRepeat:
      return a.repeat == b.repeat;
    case FillLayer::Property::kSize:
      // As in Blink, `cover` is no other size than `contain`.
      return a.size.lengths == b.size.lengths;
  }
  NOTREACHED();
}

}  // namespace

bool IsSame(const SvgPaint& a, const SvgPaint& b) {
  return a.type == b.type &&
         (a.type != SvgPaint::Type::kColor || a.color == b.color);
}

bool HaveSameLayers(const FillLayers& a,
                    const FillLayers& b,
                    FillLayer::Property property) {
  const size_t count = std::min(a.Layers().size(), b.Layers().size());
  for (size_t i = 0; i < count; ++i) {
    if (!IsSameLayer(a.Layers()[i], b.Layers()[i], property)) {
      return false;
    }
  }
  return true;
}

bool HaveSameComputedValue(CssPropertyId property_id,
                           const ComputedStyle& a,
                           const ComputedStyle& b) {
  return base::ValuesEquivalent(
      ComputedValue(property_id, a, CssValuePhase::kComputedValue),
      ComputedValue(property_id, b, CssValuePhase::kComputedValue));
}

}  // namespace css_property_equality

}  // namespace mitto
