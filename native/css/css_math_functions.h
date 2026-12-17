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

#include <optional>

namespace mitto {

enum class CssRounding {
  kNearest,
  kUp,
  kDown,
  kToZero,
};

// `a` rounded to a multiple of `b`:
// https://drafts.csswg.org/css-values/#round-func
double CssRound(CssRounding rounding, double a, double b);
double CssMod(double a, double b);
double CssRem(double a, double b);
double CssSign(double value);

// Of and in degrees, exact where 0, 45 and 90 degrees are.
double CssSin(double degrees);
double CssCos(double degrees);
double CssTan(double degrees);
double CssAsin(double value);
double CssAcos(double value);
double CssAtan(double value);
double CssAtan2(double y, double x);

// https://drafts.csswg.org/css-values-5/#random-evaluation
double CssRandomValue(double base_value,
                      double min,
                      double max,
                      std::optional<double> step);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_MATH_FUNCTIONS_H_
