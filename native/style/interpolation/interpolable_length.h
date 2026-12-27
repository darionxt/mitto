// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A length that goes over from one keyframe to the next: an amount of each
// unit, an expression that has no such form, or a keyword such as `auto`.
//
// Upstream: third_party/blink/renderer/core/animation/css_length_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_position_axis_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_length.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_length.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LENGTH_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LENGTH_H_

#include <stddef.h>

#include <array>
#include <bitset>
#include <memory>
#include <variant>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"

namespace mitto {

class CssLengthResolver;
class CssPrimitiveValue;
class CssValue;
struct CssMathNode;

class InterpolableLength final : public InterpolableValue {
 public:
  // The units that amounts are kept of. A length in another one, such as svw,
  // cqw or lh, is an expression.
  static constexpr size_t kUnitCount = 16;

  ~InterpolableLength() override;

  static std::unique_ptr<InterpolableLength> CreatePixels(double pixels);
  static std::unique_ptr<InterpolableLength> CreatePercent(double percent);
  // One that leaves what it is added to as it is.
  static std::unique_ptr<InterpolableLength> CreateNeutral();
  // `interpolate_size` is the element's, by which the keyword may go over.
  static std::unique_ptr<InterpolableLength> CreateKeyword(
      CssValueId keyword,
      EInterpolateSize interpolate_size);
  // `value` as the length that it is.
  static InterpolableLength& From(InterpolableValue& value);
  static const InterpolableLength& From(const InterpolableValue& value);
  static std::unique_ptr<InterpolableLength> From(
      std::unique_ptr<InterpolableValue> value);

  // Null for a value that is no length.
  static std::unique_ptr<InterpolableLength> MaybeConvertCssValue(
      const CssValue& value);
  // How far a position along one axis is from the left or the top.
  static std::unique_ptr<InterpolableLength> ConvertPositionAxis(
      const CssValue& value);
  // Null for a keyword that never goes over to another size of the property.
  static std::unique_ptr<InterpolableLength> MaybeConvertLength(
      const Length& length,
      CssPropertyId property_id,
      float zoom,
      EInterpolateSize interpolate_size);

  static bool CanMerge(const InterpolableLength& start,
                       const InterpolableLength& end);
  static PairwiseInterpolationValue MaybeMerge(
      std::unique_ptr<InterpolableLength> start,
      std::unique_ptr<InterpolableLength> end);

  // PreInterpolationCompositeIfNeeded() of the types that add lengths up before
  // they interpolate: `value` on top of `underlying`, both of which are
  // lengths, or as it is where the two do not go together.
  static InterpolationValue AddTo(const InterpolationValue& underlying,
                                  InterpolationValue value);

  Length CreateLength(const CssLengthResolver& resolver,
                      Length::ValueRange range) const;
  // The length in the units that it has, for a registered custom property.
  scoped_refptr<const CssPrimitiveValue> CreateCssValue() const;

  bool IsNeutral() const;
  bool HasPercentage() const;
  void SetInterpolateSize(EInterpolateSize interpolate_size);
  void SubtractFromOneHundredPercent();
  // Of a length that CanMerge() with this one.
  void Add(const InterpolableLength& other);

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  struct Amounts {
    std::array<double, kUnitCount> values = {};
    // The units that the length has, which 0px and 0% have too.
    std::bitset<kUnitCount> has_unit;
  };
  struct Keyword {
    CssValueId id;
    // Whether interpolate-size lets it go over to a length.
    bool is_interpolable;
  };
  using Expression = std::shared_ptr<CssMathNode>;

  explicit InterpolableLength(std::variant<Amounts, Keyword, Expression> value);

  static bool Accumulate(const CssMathNode& node,
                         double multiplier,
                         Amounts& amounts);

  bool IsCalcSize() const;
  Expression AsExpression() const;
  void AddZeroPercent();

  std::variant<Amounts, Keyword, Expression> value_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LENGTH_H_
