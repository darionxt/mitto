// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The numbers that properties have in a style.
//
// Upstream: third_party/blink/renderer/core/animation/number_property_functions.h
// Upstream: third_party/blink/renderer/core/animation/number_property_functions.cc

#ifndef MITTO_STYLE_INTERPOLATION_NUMBER_PROPERTY_FUNCTIONS_H_
#define MITTO_STYLE_INTERPOLATION_NUMBER_PROPERTY_FUNCTIONS_H_

#include <optional>

#include "mitto/css/css_property_id.h"

namespace mitto {

class ComputedStyle;
class ComputedStyleBuilder;

// Nullopt for a property whose value is no number, such as `auto`.
std::optional<double> GetNumberOf(CssPropertyId property_id,
                                  const ComputedStyle& style);

// The nearest number that the property takes. It is one of those that
// CssNumberInterpolationType is for.
double ClampNumberOf(CssPropertyId property_id, double value);

// Gives the property `value`, which ClampNumberOf() made, or returns false for
// one that needs a CssValue.
bool SetNumberOf(CssPropertyId property_id,
                 double value,
                 ComputedStyleBuilder& builder);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_NUMBER_PROPERTY_FUNCTIONS_H_
