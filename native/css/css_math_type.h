// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a math expression's result is, and the types that Blink's typed
// arithmetic multiplies and divides, such as a length times a length.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.h

#ifndef MITTO_CSS_CSS_MATH_TYPE_H_
#define MITTO_CSS_CSS_MATH_TYPE_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <optional>

#include "mitto/css/css_token.h"

namespace mitto {

// As Blink's CalculationResultCategory.
enum class CssCalcCategory : uint8_t {
  kNumber,
  kLength,
  kPercent,
  // A mix of lengths and percentages, or a keyword that layout resolves.
  kLengthFunction,
  kIntermediate,
  kAngle,
  // A mix of angles and percentages.
  kPercentAngle,
  kTime,
  kFrequency,
  kResolution,
  kIdent,
  kOther,
};

CssCalcCategory CssCalcCategoryOf(CssUnit unit);

// Whether a value of `category` is one in a canonical unit, with nothing that
// only layout resolves.
bool HasCanonicalUnit(CssCalcCategory category);

// https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-type
// As Blink's CSSMathType.
class CssMathType {
 public:
  CssMathType() = default;
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-create-a-type
  explicit CssMathType(CssCalcCategory category);

  static CssMathType Invalid();

  bool IsValid() const { return is_valid_; }
  CssCalcCategory Category() const;
  bool IsIntermediateResult() const;

  friend bool operator==(const CssMathType&, const CssMathType&) = default;
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-add-two-types
  friend CssMathType operator+(CssMathType type1, CssMathType type2);
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-multiply-two-types
  friend CssMathType operator*(CssMathType type1, CssMathType type2);
  friend CssMathType operator/(CssMathType type1, CssMathType type2);
  CssMathType operator-() const;

 private:
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-base-type
  // kPercent is the last one, which Category() relies on.
  enum BaseType : uint8_t {
    kLength,
    kAngle,
    kTime,
    kFrequency,
    kResolution,
    kFlex,
    kPercent,
    kNumTypes,
  };

  static CssCalcCategory CategoryOf(BaseType base_type);
  static BaseType BaseTypeOf(CssCalcCategory category);
  // Gives whichever of the two has no percent hint the other's, and says
  // whether they agree.
  static bool ShareHint(CssMathType& type1, CssMathType& type2);

  // https://drafts.css-houdini.org/css-typed-om-1/#apply-the-percent-hint
  void ApplyHint(BaseType hint);
  int SumOfPowers() const;

  // "Failure" in the specification's terms.
  bool is_valid_ = true;
  std::array<int8_t, static_cast<size_t>(kNumTypes)> powers_{};
  // https://drafts.css-houdini.org/css-typed-om-1/#cssnumericvalue-percent-hint
  std::optional<BaseType> percent_hint_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_MATH_TYPE_H_
