// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which interpolation types a registered custom property has, by its syntax.
//
// Upstream: third_party/blink/renderer/core/animation/interpolation_types_map.h
// Upstream: third_party/blink/renderer/core/animation/interpolation_types_map.cc

#ifndef MITTO_STYLE_INTERPOLATION_REGISTERED_INTERPOLATION_TYPES_H_
#define MITTO_STYLE_INTERPOLATION_REGISTERED_INTERPOLATION_TYPES_H_

#include <vector>

namespace mitto {

class CssSyntaxDefinition;
class InterpolationType;

// As InterpolationTypesOf() of a longhand has them: in the order to try them
// in, of which the last one takes in every value.
std::vector<const InterpolationType*> InterpolationTypesOf(
    const CssSyntaxDefinition& syntax);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_REGISTERED_INTERPOLATION_TYPES_H_
