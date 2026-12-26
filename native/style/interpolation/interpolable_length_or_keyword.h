// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A length, or a keyword in the place of one, which goes over into itself
// alone: the sides of a clip, and the sizes of a background.
//
// Upstream: third_party/blink/renderer/core/animation/css_clip_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/size_interpolation_functions.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LENGTH_OR_KEYWORD_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LENGTH_OR_KEYWORD_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"

namespace mitto {

class CssToLengthConversionData;
class CssValue;

class InterpolableLengthOrKeyword final : public InterpolableValue {
 public:
  explicit InterpolableLengthOrKeyword(CssValueId keyword);
  // Of a length or a keyword.
  explicit InterpolableLengthOrKeyword(const CssValue& value);
  ~InterpolableLengthOrKeyword() override;

  // `value` as the length or keyword that it is.
  static const InterpolableLengthOrKeyword& From(
      const InterpolableValue& value);

  static bool AreCompatible(const InterpolableValue& a,
                            const InterpolableValue& b);
  static PairwiseInterpolationValue MaybeMerge(
      std::unique_ptr<InterpolableValue> start,
      std::unique_ptr<InterpolableValue> end);

  // The value that leaves this one as it is when it is added to it.
  std::unique_ptr<InterpolableValue> CreateNeutral() const;
  scoped_refptr<const CssValue> CreateCssValue(
      const CssToLengthConversionData& resolver,
      Length::ValueRange range) const;

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  explicit InterpolableLengthOrKeyword(
      std::unique_ptr<InterpolableLength> length);

  // kInvalid beside a length.
  CssValueId keyword_ = CssValueId::kInvalid;
  // Null beside a keyword.
  std::unique_ptr<InterpolableLength> length_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LENGTH_OR_KEYWORD_H_
