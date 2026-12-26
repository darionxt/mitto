// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the properties that go over as lengths have in a style.
//
// Upstream: third_party/blink/renderer/core/animation/length_property_functions.cc
// Upstream: third_party/blink/renderer/core/animation/length_property_functions.h

#ifndef MITTO_STYLE_INTERPOLATION_LENGTH_PROPERTY_FUNCTIONS_H_
#define MITTO_STYLE_INTERPOLATION_LENGTH_PROPERTY_FUNCTIONS_H_

#include <optional>

#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"

namespace mitto {

class ComputedStyle;

// Whether the lengths of the property grow with the zoom.
bool IsZoomedLength(CssPropertyId property_id);

Length::ValueRange LengthRangeOf(CssPropertyId property_id);

// Whether the keyword is a size of the property that others can go over to,
// where interpolate-size or a calc-size() allows it.
bool IsInterpolableSizeKeyword(CssPropertyId property_id, CssValueId keyword);

// What a keyword that stands for a length is, such as `thin`.
std::optional<double> GetPixelsOfKeyword(CssPropertyId property_id,
                                         CssValueId keyword);

// The property's length in `style`, which may be a keyword, or nullopt if it
// has another value, such as a number.
std::optional<Length> GetLengthOf(CssPropertyId property_id,
                                  const ComputedStyle& style);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_LENGTH_PROPERTY_FUNCTIONS_H_
