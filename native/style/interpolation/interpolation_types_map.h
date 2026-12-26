// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which interpolation types each property has.
//
// Upstream: third_party/blink/renderer/core/animation/interpolation_types_map.h
// Upstream: third_party/blink/renderer/core/animation/interpolation_types_map.cc

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLATION_TYPES_MAP_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLATION_TYPES_MAP_H_

#include "base/containers/span.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

class InterpolationType;

// Those of a longhand, or of any custom property for kVariable, in the order
// to try them in. The last one takes in every value.
base::span<const InterpolationType* const> InterpolationTypesOf(
    CssPropertyId property_id);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLATION_TYPES_MAP_H_
