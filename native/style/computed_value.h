// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The CSS value that each property has in a computed style, as
// getComputedStyle() and computedStyleMap() show it:
// https://drafts.csswg.org/cssom/#resolved-values
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_property.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_property.h
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#ifndef MITTO_STYLE_COMPUTED_VALUE_H_
#define MITTO_STYLE_COMPUTED_VALUE_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/geometry/layout_unit.h"

namespace mitto {

class ComputedStyle;

enum class CssValuePhase {
  // What computedStyleMap() and a container's style() query take.
  kComputedValue,
  // What getComputedStyle() takes.
  kResolvedValue,
};

// What layout made of a grid's tracks in one axis.
struct UsedGridTracks {
  // The size of each, implicit ones too, in layout's pixels.
  std::vector<LayoutUnit> sizes;
  // Where the explicit grid starts and ends, as numbers of tracks.
  uint32_t explicit_start = 0;
  uint32_t explicit_end = 0;
  // The tracks that repeat(auto-fill, ...) or repeat(auto-fit, ...) gave.
  uint32_t auto_repeat_track_count = 0;
  // Whether the tracks are the parent grid's.
  bool is_subgrid = false;
};

// The lengths that a box has after layout.
class UsedLengths {
 public:
  // In layout's pixels, or none where the resolved value of the property, a
  // physical longhand, is the computed one.
  virtual std::optional<float> LengthOf(CssPropertyId longhand) const = 0;
  // The tracks in the axis of `longhand`, which is grid-template-columns or
  // grid-template-rows, or none for a box that is no grid.
  virtual std::optional<UsedGridTracks> GridTracksOf(
      CssPropertyId longhand) const = 0;

 protected:
  ~UsedLengths() = default;
};

// The value of a property, or null for a shorthand that cannot say what its
// longhands are and for a property whose value the style does not hold.
// `property_id` is no custom property and no alias. A value that waits for a
// box, such as a width of 50%, is what an element without one has, and
// `overlay` what an element outside the top layer has, unless `used_lengths`,
// those of the element's box, has another.
scoped_refptr<const CssValue> ComputedValue(
    CssPropertyId property_id,
    const ComputedStyle& style,
    CssValuePhase phase,
    const UsedLengths* used_lengths = nullptr);

// Whether a style holds the value of a property, which ComputedValue() may
// still have none of for a shorthand.
bool HoldsValueOf(CssPropertyId property_id);

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_VALUE_H_
