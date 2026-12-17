// Copyright 2023 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What CSS's round(), mod(), rem(), sign(), random() and trigonometric
// functions give.
//
// Upstream: third_party/blink/renderer/platform/geometry/math_functions.h
// Upstream: third_party/blink/renderer/platform/geometry/math_functions.cc

#ifndef MITTO_CSS_CSS_MATH_FUNCTIONS_H_
#define MITTO_CSS_CSS_MATH_FUNCTIONS_H_

#include <concepts>
#include <optional>

namespace mitto {

enum class CssRounding {
  kNearest,
  kUp,
  kDown,
  kToZero,
};

// Each of these calculates in doubles, as the value of a math function does, or
// in floats, as a calculated length does.

// `a` rounded to a multiple of `b`:
// https://drafts.csswg.org/css-values/#round-func
template <std::floating_point T>
T CssRound(CssRounding rounding, T a, T b);
template <std::floating_point T>
T CssMod(T a, T b);
template <std::floating_point T>
T CssRem(T a, T b);
template <std::floating_point T>
T CssSign(T value);

// Of and in degrees, exact where 0, 45 and 90 degrees are.
template <std::floating_point T>
T CssSin(T degrees);
template <std::floating_point T>
T CssCos(T degrees);
template <std::floating_point T>
T CssTan(T degrees);
template <std::floating_point T>
T CssAsin(T value);
template <std::floating_point T>
T CssAcos(T value);
template <std::floating_point T>
T CssAtan(T value);
template <std::floating_point T>
T CssAtan2(T y, T x);

// https://drafts.csswg.org/css-values-5/#random-evaluation
double CssRandomValue(double base_value,
                      double min,
                      double max,
                      std::optional<double> step);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_MATH_FUNCTIONS_H_
