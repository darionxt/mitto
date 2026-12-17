// Copyright 2023 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_math_functions.h"

#include <array>
#include <cmath>
#include <concepts>
#include <limits>
#include <utility>

#include "base/numerics/angle_conversions.h"
#include "base/numerics/safe_conversions.h"
#include "ui/gfx/geometry/sin_cos_degrees.h"

namespace mitto {

namespace {

template <std::floating_point T>
constexpr T kNaN = std::numeric_limits<T>::quiet_NaN();
template <std::floating_point T>
constexpr T kInfinity = std::numeric_limits<T>::infinity();

// The multiples of `b` below and above `a`.
template <std::floating_point T>
std::pair<T, T> NearestMultiples(T a, T b) {
  const bool is_negative = a < 0.0;
  a = std::abs(a);
  b = std::abs(b);
  // std::fmod() gives the lower multiple without problems of rounding or
  // range.
  T c = -std::fmod(a, b);
  T lower = a + c;
  // In order of magnitude, so that their sum has none either, as where one is
  // very small beside the others.
  if (std::abs(a) > std::abs(c)) {
    std::swap(a, c);
  }
  if (std::abs(a) > std::abs(b)) {
    std::swap(a, b);
  }
  if (std::abs(b) > std::abs(c)) {
    std::swap(b, c);
  }
  T upper = a + b + c;
  if (is_negative) {
    std::swap(lower, upper);
    lower = -lower;
    upper = -upper;
  }
  return {lower, upper};
}

template <std::floating_point T>
T RoundDown(T a, T b) {
  if (!std::isinf(a) && std::isinf(b)) {
    if (!a) {
      return a;
    }
    return std::signbit(a) ? -kInfinity<T> : +0.0;
  }
  return NearestMultiples(a, b).first;
}

}  // namespace

// Blink's EvaluateSteppedValueFunction(), with
// PreCheckSteppedValueFunctionArguments().
// https://drafts.csswg.org/css-values/#round-infinities
template <std::floating_point T>
T CssRound(CssRounding rounding, T a, T b) {
  if (b == 0.0 || (std::isinf(a) && std::isinf(b))) {
    return kNaN<T>;
  }
  if (std::fmod(a, b) == 0.0 || (std::isinf(a) && !std::isinf(b))) {
    return a;
  }
  const bool to_infinite_step = !std::isinf(a) && std::isinf(b);
  auto [lower, upper] = NearestMultiples(a, b);
  switch (rounding) {
    case CssRounding::kNearest: {
      if (to_infinite_step) {
        return std::signbit(a) ? -0.0 : +0.0;
      }
      // A tie goes to the upper multiple, which is the lower one in magnitude
      // of a negative value.
      const bool a_is_negative = a < 0.0;
      if (a_is_negative) {
        std::swap(lower, upper);
      }
      const T distance = std::abs(std::fmod(a, b));
      const T half_b = std::abs(b) / 2;
      return distance < half_b || (a_is_negative && distance == half_b) ? lower
                                                                        : upper;
    }
    case CssRounding::kUp:
      if (to_infinite_step) {
        if (!a) {
          return a;
        }
        return std::signbit(a) ? -0.0 : kInfinity<T>;
      }
      return upper;
    case CssRounding::kDown:
      return RoundDown(a, b);
    case CssRounding::kToZero:
      if (to_infinite_step) {
        return std::signbit(a) ? -0.0 : +0.0;
      }
      return std::abs(upper) < std::abs(lower) ? upper : lower;
  }
}

template <std::floating_point T>
T CssMod(T a, T b) {
  if (b == 0.0 || std::isinf(a)) {
    return kNaN<T>;
  }
  if (std::isinf(b) && std::signbit(a) != std::signbit(b)) {
    return kNaN<T>;
  }
  // Between zero and `b`, where std::fmod() gives the sign of `a`.
  const T result = std::fmod(a, b);
  if (result == 0.0) {
    return std::copysign(0.0, b);
  }
  return std::signbit(result) != std::signbit(b) ? result + b : result;
}

template <std::floating_point T>
T CssRem(T a, T b) {
  if (b == 0.0 || std::isinf(a)) {
    return kNaN<T>;
  }
  return std::fmod(a, b);
}

template <std::floating_point T>
T CssSign(T value) {
  if (value == 0 || std::isnan(value)) {
    return value;
  }
  return value > 0 ? 1 : -1;
}

template <std::floating_point T>
T CssSin(T degrees) {
  return gfx::SinCosDegrees(degrees).sin;
}

template <std::floating_point T>
T CssCos(T degrees) {
  return gfx::SinCosDegrees(degrees).cos;
}

template <std::floating_point T>
T CssTan(T degrees) {
  // Exact where the octants meet, within a limit that is safe for an int.
  if (degrees > -90000000.0 && degrees < 90000000.0) {
    const T octants = degrees / 45.0;
    const int octant = static_cast<int>(octants);
    if (octant == octants) {
      constexpr std::array<T, 8> kTanOfOctants = {
          0.0, 1.0, kInfinity<T>, -1.0, 0.0, 1.0, -kInfinity<T>, -1.0,
      };
      return kTanOfOctants[octant & 7];
    }
  }
  return std::tan(base::DegToRad(degrees));
}

template <std::floating_point T>
T CssAsin(T value) {
  return base::RadToDeg(std::asin(value));
}

template <std::floating_point T>
T CssAcos(T value) {
  return base::RadToDeg(std::acos(value));
}

template <std::floating_point T>
T CssAtan(T value) {
  return base::RadToDeg(std::atan(value));
}

template <std::floating_point T>
T CssAtan2(T y, T x) {
  return base::RadToDeg(std::atan2(y, x));
}

#define INSTANTIATE_FUNCTIONS(T)                 \
  template T CssRound<T>(CssRounding, T a, T b); \
  template T CssMod<T>(T a, T b);                \
  template T CssRem<T>(T a, T b);                \
  template T CssSign<T>(T value);                \
  template T CssSin<T>(T degrees);               \
  template T CssCos<T>(T degrees);               \
  template T CssTan<T>(T degrees);               \
  template T CssAsin<T>(T value);                \
  template T CssAcos<T>(T value);                \
  template T CssAtan<T>(T value);                \
  template T CssAtan2<T>(T y, T x);

INSTANTIATE_FUNCTIONS(double)
INSTANTIATE_FUNCTIONS(float)

#undef INSTANTIATE_FUNCTIONS

double CssRandomValue(double base_value,
                      double min,
                      double max,
                      std::optional<double> step) {
  if (max < min) {
    max = min;
  }
  if (std::isinf(min)) {
    return min;
  }
  if (std::isinf(max - min) || std::isnan(min) || std::isnan(max)) {
    return kNaN<double>;
  }
  if (!step) {
    return min + base_value * (max - min);
  }
  if (std::isinf(*step)) {
    return min;
  }
  if (std::isnan(*step)) {
    return kNaN<double>;
  }
  if (*step <= 0) {
    return min + base_value * (max - min);
  }
  const int steps = base::saturated_cast<int>((max - min) / *step);
  const int index =
      base::saturated_cast<int>(RoundDown(base_value * (steps + 1.0), 1.0));
  return min + index * *step;
}

}  // namespace mitto
