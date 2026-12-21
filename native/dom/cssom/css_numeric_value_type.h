// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of a CSSNumericValue: the power of each base type, and what its
// percentages are of. CssMathType is that of a parsed calculation, which
// matches types up by rules of its own.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_numeric_value_type.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_numeric_value_type.cc

#ifndef MITTO_DOM_CSSOM_CSS_NUMERIC_VALUE_TYPE_H_
#define MITTO_DOM_CSSOM_CSS_NUMERIC_VALUE_TYPE_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <optional>

#include "mitto/css/css_token.h"

namespace mitto {

// https://drafts.css-houdini.org/css-typed-om-1/#numeric-typing
class CSSNumericValueType {
 public:
  // In the order in which Add() tries them as the percent hint.
  enum class BaseType : uint8_t {
    kLength,
    kAngle,
    kTime,
    kFrequency,
    kResolution,
    kFlex,
    kPercent,
  };
  static constexpr size_t kNumBaseTypes = 7;

  // Of a value in `unit` to the power of `exponent`, or of a plain number.
  explicit CSSNumericValueType(CssUnit unit = CssUnit::kNumber,
                               int exponent = 1);

  CSSNumericValueType NegateExponents() const;
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-add-two-types
  // nullopt for types that do not go together, as in the next one.
  static std::optional<CSSNumericValueType> Add(CSSNumericValueType type1,
                                                CSSNumericValueType type2);
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-multiply-two-types
  static std::optional<CSSNumericValueType> Multiply(CSSNumericValueType type1,
                                                     CSSNumericValueType type2);

  int Exponent(BaseType type) const {
    return exponents_[static_cast<size_t>(type)];
  }
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-percent-hint
  std::optional<BaseType> PercentHint() const { return percent_hint_; }

  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-match
  // `base_type` is not kPercent.
  bool MatchesBaseType(BaseType base_type) const;
  bool MatchesPercentage() const;
  bool MatchesBaseTypePercentage(BaseType base_type) const;
  bool MatchesNumber() const;

 private:
  void SetExponent(BaseType type, int exponent) {
    exponents_[static_cast<size_t>(type)] = exponent;
  }
  void ApplyPercentHint(BaseType hint);
  // Gives whichever of the two has no percent hint the other's, and says
  // whether they agree.
  static bool ShareHint(CSSNumericValueType& type1, CSSNumericValueType& type2);
  bool HasNoExponents() const;
  // Whether the type is `base_type` to the power of 1 and nothing else.
  bool IsOnly(BaseType base_type) const;

  std::array<int, kNumBaseTypes> exponents_{};
  std::optional<BaseType> percent_hint_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_NUMERIC_VALUE_TYPE_H_
