// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller ( mueller@kde.org )
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2011 Rik Cabanier (cabanier@adobe.com)
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/style/length.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/values_equivalent.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/blend.h"
#include "mitto/style/calculation_value.h"

namespace mitto {

PixelsAndPercent& PixelsAndPercent::operator+=(const PixelsAndPercent& other) {
  pixels += other.pixels;
  percent += other.percent;
  has_explicit_pixels |= other.has_explicit_pixels;
  has_explicit_percent |= other.has_explicit_percent;
  return *this;
}

PixelsAndPercent& PixelsAndPercent::operator-=(const PixelsAndPercent& other) {
  pixels -= other.pixels;
  percent -= other.percent;
  has_explicit_pixels |= other.has_explicit_pixels;
  has_explicit_percent |= other.has_explicit_percent;
  return *this;
}

PixelsAndPercent& PixelsAndPercent::operator*=(float number) {
  pixels *= number;
  percent *= number;
  return *this;
}

Length::Length() = default;

Length::Length(Type type) : type_(type) {
  DCHECK_NE(type, kCalculated);
}

Length::Length(double value, Type type)
    : value_(ClampToFloat(value)), type_(type) {
  DCHECK_NE(type, kCalculated);
}

Length::Length(scoped_refptr<const CalculationValue> calculation)
    : type_(kCalculated), calculation_(std::move(calculation)) {
  CHECK(calculation_);
}

Length::Length(const Length&) = default;

Length::Length(Length&& other) noexcept
    : value_(std::exchange(other.value_, 0)),
      type_(std::exchange(other.type_, kAuto)),
      quirk_(std::exchange(other.quirk_, false)),
      calculation_(std::move(other.calculation_)) {}

Length& Length::operator=(const Length&) = default;

Length& Length::operator=(Length&& other) noexcept {
  if (this != &other) {
    value_ = std::exchange(other.value_, 0);
    type_ = std::exchange(other.type_, kAuto);
    quirk_ = std::exchange(other.quirk_, false);
    calculation_ = std::move(other.calculation_);
  }
  return *this;
}

Length::~Length() = default;

// static
const Length& Length::Auto() {
  static const base::NoDestructor<Length> length(kAuto);
  return *length;
}

// static
const Length& Length::Stretch() {
  static const base::NoDestructor<Length> length(kStretch);
  return *length;
}

// static
const Length& Length::FitContent() {
  static const base::NoDestructor<Length> length(kFitContent);
  return *length;
}

// static
const Length& Length::MaxContent() {
  static const base::NoDestructor<Length> length(kMaxContent);
  return *length;
}

// static
const Length& Length::MinContent() {
  static const base::NoDestructor<Length> length(kMinContent);
  return *length;
}

// static
const Length& Length::MinIntrinsic() {
  static const base::NoDestructor<Length> length(kMinIntrinsic);
  return *length;
}

// static
const Length& Length::Content() {
  static const base::NoDestructor<Length> length(kContent);
  return *length;
}

// static
const Length& Length::None() {
  static const base::NoDestructor<Length> length(kNone);
  return *length;
}

bool Length::operator==(const Length& other) const {
  return type_ == other.type_ && quirk_ == other.quirk_ &&
         value_ == other.value_ &&
         base::ValuesEquivalent(calculation_, other.calculation_);
}

float Length::Pixels() const {
  DCHECK(IsFixed());
  return value_;
}

float Length::Percent() const {
  DCHECK(IsPercent());
  return value_;
}

float Length::Flex() const {
  DCHECK(IsFlex());
  return value_;
}

PixelsAndPercent Length::GetPixelsAndPercent() const {
  switch (type_) {
    case kFixed:
      return {.pixels = value_, .has_explicit_pixels = true};
    case kPercent:
      return {.percent = value_, .has_explicit_percent = true};
    case kCalculated:
      return calculation_->GetPixelsAndPercent();
    default:
      NOTREACHED();
  }
}

const CalculationValue& Length::GetCalculationValue() const {
  CHECK(IsCalculated());
  return *calculation_;
}

scoped_refptr<const CalculationValue> Length::AsCalculationValue() const {
  if (IsCalculated()) {
    return calculation_;
  }
  return base::MakeRefCounted<CalculationValue>(GetPixelsAndPercent(),
                                                ValueRange::kAll);
}

bool Length::IsZero() const {
  DCHECK(!IsNone());
  return !IsCalculated() && !value_;
}

bool Length::HasAuto() const {
  return IsCalculated() ? calculation_->HasAuto() : IsAuto();
}

bool Length::HasContentOrIntrinsic() const {
  if (IsCalculated()) {
    return calculation_->HasContentOrIntrinsicSize();
  }
  return type_ == kMinContent || type_ == kMaxContent || type_ == kFitContent ||
         type_ == kMinIntrinsic || type_ == kContent;
}

bool Length::HasAutoOrContentOrIntrinsic() const {
  return HasAuto() || HasContentOrIntrinsic();
}

bool Length::HasPercent() const {
  return IsCalculated() ? calculation_->HasPercent() : IsPercent();
}

bool Length::HasPercentOrStretch() const {
  return HasPercent() || HasStretch();
}

bool Length::HasStretch() const {
  return IsCalculated() ? calculation_->HasStretch() : IsStretch();
}

bool Length::HasMinContent() const {
  return IsCalculated() ? calculation_->HasMinContent() : IsMinContent();
}

bool Length::HasMaxContent() const {
  return IsCalculated() ? calculation_->HasMaxContent() : IsMaxContent();
}

bool Length::HasFitContent() const {
  return IsCalculated() ? calculation_->HasFitContent() : IsFitContent();
}

bool Length::HasOnlyFixedAndPercent() const {
  return IsCalculated() ? calculation_->HasOnlyFixedAndPercent()
                        : IsFixed() || IsPercent();
}

float Length::NonNanCalculatedValue(float max_value,
                                    const EvaluationInput& input) const {
  return GetCalculationValue().Evaluate(max_value, input);
}

Length Length::Multiplied(float max_value, double factor) const {
  Length result = IsCalculated()
                      ? Length::Fixed(NonNanCalculatedValue(max_value, {}))
                      : *this;
  result.value_ *= factor;
  return result;
}

Length Length::SubtractFromOneHundredPercent() const {
  if (IsPercent()) {
    return Length::Percent(100 - value_);
  }
  DCHECK(CanConvertToCalculation());
  return Length(AsCalculationValue()->SubtractFromOneHundredPercent());
}

Length Length::Add(const Length& other) const {
  CHECK(CanConvertToCalculation());
  if (IsFixed() && other.IsFixed()) {
    return Length::Fixed(value_ + other.value_);
  }
  if (IsPercent() && other.IsPercent()) {
    return Length::Percent(value_ + other.value_);
  }
  return Length(AsCalculationValue()->Add(*other.AsCalculationValue()));
}

Length Length::Blend(const Length& from,
                     double progress,
                     ValueRange range) const {
  DCHECK(CanConvertToCalculation());
  DCHECK(from.CanConvertToCalculation());
  if (progress == 0) {
    return from;
  }
  if (progress == 1) {
    return *this;
  }
  if (IsCalculated() || from.IsCalculated() ||
      (type_ != from.type_ && !IsZero() && !from.IsZero())) {
    return Length(AsCalculationValue()->Blend(*from.AsCalculationValue(),
                                              progress, range));
  }
  if (IsZero() && from.IsZero()) {
    return *this;
  }

  float value = mitto::Blend(from.value_, value_, progress);
  if (std::isinf(value)) {
    value = std::copysign(std::numeric_limits<float>::max(), value);
  }
  if (range == ValueRange::kNonNegative) {
    value = std::max(value, 0.0f);
  }
  return Length(value, IsZero() ? from.type_ : type_);
}

Length Length::Zoom(double factor) const {
  switch (type_) {
    case kFixed:
      return Length::Fixed(value_ * factor);
    case kCalculated:
      return Length(calculation_->Zoom(factor));
    default:
      return *this;
  }
}

}  // namespace mitto
