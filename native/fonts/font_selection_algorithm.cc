// Copyright (C) 2017 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_algorithm.cc

#include "mitto/fonts/font_selection_algorithm.h"

#include <algorithm>

#include "base/check.h"

namespace mitto::fonts {

namespace {

constexpr FontSelectionValue kZero;
constexpr FontSelectionValue kNormalWidth(kNormalWidthValue);
constexpr FontSelectionValue kItalicThreshold(kItalicSlopeValue);
constexpr FontSelectionValue kLowerWeightSearchThreshold(400);
constexpr FontSelectionValue kUpperWeightSearchThreshold(500);

}  // namespace

FontSelectionValue FontSelectionAlgorithm::StretchDistance(
    const FontSelectionCapabilities& capabilities) const {
  const FontSelectionRange& width = capabilities.width;
  DCHECK(width.IsValid());
  if (width.Includes(request_.width)) {
    return kZero;
  }

  if (request_.width > kNormalWidth) {
    if (width.minimum > request_.width) {
      return width.minimum - request_.width;
    }
    DCHECK(width.maximum < request_.width);
    const FontSelectionValue threshold =
        std::max(request_.width, capabilities_bounds_.width.maximum);
    return threshold - width.maximum;
  }

  if (width.maximum < request_.width) {
    return request_.width - width.maximum;
  }
  DCHECK(width.minimum > request_.width);
  const FontSelectionValue threshold =
      std::min(request_.width, capabilities_bounds_.width.minimum);
  return width.minimum - threshold;
}

FontSelectionValue FontSelectionAlgorithm::StyleDistance(
    const FontSelectionCapabilities& capabilities) const {
  const FontSelectionRange& slope = capabilities.slope;
  DCHECK(slope.IsValid());
  if (slope.Includes(request_.slope)) {
    return kZero;
  }

  if (request_.slope >= kItalicThreshold) {
    if (slope.minimum > request_.slope) {
      return slope.minimum - request_.slope;
    }
    DCHECK(request_.slope > slope.maximum);
    const FontSelectionValue threshold =
        std::max(request_.slope, capabilities_bounds_.slope.maximum);
    return threshold - slope.maximum;
  }

  if (request_.slope >= kZero) {
    if (slope.maximum >= kZero && slope.maximum < request_.slope) {
      return request_.slope - slope.maximum;
    }
    if (slope.minimum > request_.slope) {
      return slope.minimum;
    }
    DCHECK(slope.maximum < kZero);
    const FontSelectionValue threshold =
        std::max(request_.slope, capabilities_bounds_.slope.maximum);
    return threshold - slope.maximum;
  }

  if (request_.slope > -kItalicThreshold) {
    if (slope.minimum > request_.slope && slope.minimum <= kZero) {
      return slope.minimum - request_.slope;
    }
    if (slope.maximum < request_.slope) {
      return -slope.maximum;
    }
    DCHECK(slope.minimum > kZero);
    const FontSelectionValue threshold =
        std::min(request_.slope, capabilities_bounds_.slope.minimum);
    return slope.minimum - threshold;
  }

  if (slope.maximum < request_.slope) {
    return request_.slope - slope.maximum;
  }
  DCHECK(slope.minimum > request_.slope);
  const FontSelectionValue threshold =
      std::min(request_.slope, capabilities_bounds_.slope.minimum);
  return slope.minimum - threshold;
}

FontSelectionValue FontSelectionAlgorithm::WeightDistance(
    const FontSelectionCapabilities& capabilities) const {
  const FontSelectionRange& weight = capabilities.weight;
  DCHECK(weight.IsValid());
  if (weight.Includes(request_.weight)) {
    return kZero;
  }

  if (request_.weight >= kLowerWeightSearchThreshold &&
      request_.weight <= kUpperWeightSearchThreshold) {
    if (weight.minimum > request_.weight &&
        weight.minimum <= kUpperWeightSearchThreshold) {
      return weight.minimum - request_.weight;
    }
    if (weight.maximum < request_.weight) {
      return kUpperWeightSearchThreshold - weight.maximum;
    }
    DCHECK(weight.minimum > kUpperWeightSearchThreshold);
    const FontSelectionValue threshold =
        std::min(request_.weight, capabilities_bounds_.weight.minimum);
    return weight.minimum - threshold;
  }

  if (request_.weight < kLowerWeightSearchThreshold) {
    if (weight.maximum < request_.weight) {
      return request_.weight - weight.maximum;
    }
    DCHECK(weight.minimum > request_.weight);
    const FontSelectionValue threshold =
        std::min(request_.weight, capabilities_bounds_.weight.minimum);
    return weight.minimum - threshold;
  }

  if (weight.minimum > request_.weight) {
    return weight.minimum - request_.weight;
  }
  DCHECK(weight.maximum < request_.weight);
  const FontSelectionValue threshold =
      std::max(request_.weight, capabilities_bounds_.weight.maximum);
  return threshold - weight.maximum;
}

bool FontSelectionAlgorithm::IsBetterMatchForRequest(
    const FontSelectionCapabilities& first_capabilities,
    const FontSelectionCapabilities& second_capabilities) const {
  const FontSelectionValue stretch_distance_first =
      StretchDistance(first_capabilities);
  const FontSelectionValue stretch_distance_second =
      StretchDistance(second_capabilities);
  if (stretch_distance_first != stretch_distance_second) {
    return stretch_distance_first < stretch_distance_second;
  }

  const FontSelectionValue style_distance_first =
      StyleDistance(first_capabilities);
  const FontSelectionValue style_distance_second =
      StyleDistance(second_capabilities);
  if (style_distance_first != style_distance_second) {
    return style_distance_first < style_distance_second;
  }

  return WeightDistance(first_capabilities) <
         WeightDistance(second_capabilities);
}

}  // namespace mitto::fonts
