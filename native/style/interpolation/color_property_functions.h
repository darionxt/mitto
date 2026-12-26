// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the properties that go over as colors have in a style. Those of a link
// that has been visited, which Blink animates too, no script may see.
//
// Upstream: third_party/blink/renderer/core/animation/color_property_functions.cc
// Upstream: third_party/blink/renderer/core/animation/color_property_functions.h
// Upstream: third_party/blink/renderer/core/animation/css_color_interpolation_type.cc

#ifndef MITTO_STYLE_INTERPOLATION_COLOR_PROPERTY_FUNCTIONS_H_
#define MITTO_STYLE_INTERPOLATION_COLOR_PROPERTY_FUNCTIONS_H_

#include <optional>

#include "mitto/css/color.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/style_color.h"

namespace mitto {

class ComputedStyle;
class ComputedStyleGetters;

// The property's color in `style`, or nullopt for `auto`.
std::optional<StyleColor> GetColorOf(CssPropertyId property_id,
                                     const ComputedStyle& style);

// What currentcolor is for the property.
Color GetCurrentColorFor(CssPropertyId property_id,
                         const ComputedStyleGetters& style);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_COLOR_PROPERTY_FUNCTIONS_H_
