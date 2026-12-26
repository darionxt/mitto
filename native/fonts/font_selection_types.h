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
// The weight, the width and the slope that a style asks a family for, and those
// that one of its faces has.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_types.h

#ifndef MITTO_FONTS_FONT_SELECTION_TYPES_H_
#define MITTO_FONTS_FONT_SELECTION_TYPES_H_

#include <stdint.h>

#include <algorithm>
#include <compare>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"

namespace mitto::fonts {

// The values of `font-style`, `font-weight` and `font-stretch` that Blink's
// rules turn on. An oblique's angle is in degrees.
inline constexpr float kNormalSlopeValue = 0;
inline constexpr float kItalicSlopeValue = 14;
inline constexpr float kNormalWeightValue = 400;
inline constexpr float kBoldThreshold = 600;
inline constexpr float kBoldWeightValue = 700;
inline constexpr float kNormalWidthValue = 100;

// A weight, a stretch in percent or a slope in degrees, which counts in
// quarters. Any rest is cut off.
class FontSelectionValue {
 public:
  constexpr FontSelectionValue() = default;
  explicit constexpr FontSelectionValue(double value)
      : quarters_(base::saturated_cast<int16_t>(value * 4)) {}

  constexpr auto operator<=>(const FontSelectionValue&) const = default;

  constexpr FontSelectionValue operator+(FontSelectionValue other) const {
    return FromQuarters(quarters_ + other.quarters_);
  }
  constexpr FontSelectionValue operator-(FontSelectionValue other) const {
    return FromQuarters(quarters_ - other.quarters_);
  }
  constexpr FontSelectionValue operator-() const {
    return FromQuarters(-quarters_);
  }

  constexpr float value() const { return quarters_ / 4.0f; }
  constexpr int16_t quarters() const { return quarters_; }

 private:
  // As Blink does, a sum that 16 bits do not hold wraps around.
  static constexpr FontSelectionValue FromQuarters(int quarters) {
    FontSelectionValue made;
    made.quarters_ = static_cast<int16_t>(quarters);
    return made;
  }

  int16_t quarters_ = 0;
};

// What a face has of one of the three, as its descriptor says.
struct FontSelectionRange {
  // Whether the descriptor was `auto`, which the ranges of a variable font's
  // axes then replace, is no part of what the range is.
  constexpr bool operator==(const FontSelectionRange& other) const {
    return minimum == other.minimum && maximum == other.maximum;
  }

  constexpr bool IsValid() const { return minimum <= maximum; }
  constexpr bool IsRange() const { return maximum > minimum; }

  constexpr bool Includes(FontSelectionValue target) const {
    return target >= minimum && target <= maximum;
  }

  void Expand(const FontSelectionRange& other) {
    DCHECK(other.IsValid());
    if (!IsValid()) {
      *this = other;
    } else {
      minimum = std::min(minimum, other.minimum);
      maximum = std::max(maximum, other.maximum);
    }
  }

  FontSelectionValue ClampToRange(FontSelectionValue value) const {
    CHECK(IsValid());
    return std::clamp(value, minimum, maximum);
  }

  // None at all, before the first of a family's faces says one.
  FontSelectionValue minimum{1};
  FontSelectionValue maximum{0};
  bool is_set_from_auto = true;
};

// What a style asks for.
struct FontSelectionRequest {
  constexpr auto operator<=>(const FontSelectionRequest&) const = default;

  FontSelectionValue weight;
  FontSelectionValue width;
  FontSelectionValue slope;
};

// What a face has, or all the faces of a family.
struct FontSelectionCapabilities {
  constexpr bool operator==(const FontSelectionCapabilities&) const = default;

  bool IsValid() const {
    return width.IsValid() && slope.IsValid() && weight.IsValid();
  }

  bool HasRange() const {
    return width.IsRange() || slope.IsRange() || weight.IsRange();
  }

  void Expand(const FontSelectionCapabilities& other) {
    width.Expand(other.width);
    slope.Expand(other.slope);
    weight.Expand(other.weight);
  }

  FontSelectionRange width = {.minimum = {}, .maximum = {}};
  FontSelectionRange slope = {.minimum = {}, .maximum = {}};
  FontSelectionRange weight = {.minimum = {}, .maximum = {}};
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_SELECTION_TYPES_H_
