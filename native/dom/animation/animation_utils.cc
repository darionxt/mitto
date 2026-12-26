// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/animation_utils.h"

#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/layout/used_lengths.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/custom_property.h"

namespace mitto {

scoped_refptr<const CssValue> KeyframeValueFromComputedStyle(
    const CssPropertyName& property,
    const ComputedStyle& style,
    const LayoutObject* layout_object) {
  if (property.IsCustomProperty()) {
    return CustomPropertyValue(style, property.custom_property_name());
  }
  if (property.id() == CssPropertyId::kTransform && layout_object) {
    return BoxUsedLengths(*layout_object).ComputedTransformList(style);
  }
  return ComputedValue(property.id(), style, CssValuePhase::kComputedValue);
}

}  // namespace mitto
