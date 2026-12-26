// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/size_interpolation_functions.cc

#include "mitto/style/interpolation/interpolable_length_or_keyword.h"

#include <memory>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"

namespace mitto {

InterpolableLengthOrKeyword::InterpolableLengthOrKeyword(CssValueId keyword)
    : keyword_(keyword) {
  DCHECK_NE(keyword, CssValueId::kInvalid);
}

InterpolableLengthOrKeyword::InterpolableLengthOrKeyword(
    const CssValue& value) {
  if (const auto* const identifier = DynamicTo<CssIdentifierValue>(&value)) {
    keyword_ = identifier->value_id();
    return;
  }
  length_ = InterpolableLength::MaybeConvertCssValue(value);
  CHECK(length_);
}

InterpolableLengthOrKeyword::InterpolableLengthOrKeyword(
    std::unique_ptr<InterpolableLength> length)
    : length_(std::move(length)) {}

InterpolableLengthOrKeyword::~InterpolableLengthOrKeyword() = default;

// static
const InterpolableLengthOrKeyword& InterpolableLengthOrKeyword::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableLengthOrKeyword&>(value);
}

// static
bool InterpolableLengthOrKeyword::AreCompatible(const InterpolableValue& a,
                                                const InterpolableValue& b) {
  return From(a).keyword_ == From(b).keyword_;
}

// static
PairwiseInterpolationValue InterpolableLengthOrKeyword::MaybeMerge(
    std::unique_ptr<InterpolableValue> start,
    std::unique_ptr<InterpolableValue> end) {
  return AreCompatible(*start, *end)
             ? PairwiseInterpolationValue(std::move(start), std::move(end))
             : PairwiseInterpolationValue();
}

std::unique_ptr<InterpolableValue> InterpolableLengthOrKeyword::CreateNeutral()
    const {
  return length_ ? base::WrapUnique(new InterpolableLengthOrKeyword(
                       InterpolableLength::CreateNeutral()))
                 : Clone();
}

scoped_refptr<const CssValue> InterpolableLengthOrKeyword::CreateCssValue(
    const CssToLengthConversionData& resolver,
    Length::ValueRange range) const {
  if (!length_) {
    return base::MakeRefCounted<CssIdentifierValue>(keyword_);
  }
  return CssValueOfLength(length_->CreateLength(resolver, range),
                          resolver.zoom());
}

std::unique_ptr<InterpolableValue> InterpolableLengthOrKeyword::Clone() const {
  return length_ ? base::WrapUnique(new InterpolableLengthOrKeyword(
                       InterpolableLength::From(length_->Clone())))
                 : std::make_unique<InterpolableLengthOrKeyword>(keyword_);
}

std::unique_ptr<InterpolableValue> InterpolableLengthOrKeyword::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  DCHECK(AreCompatible(*this, to));
  return length_ ? base::WrapUnique(
                       new InterpolableLengthOrKeyword(InterpolableLength::From(
                           length_->Interpolate(*From(to).length_, progress))))
                 : Clone();
}

void InterpolableLengthOrKeyword::ScaleAndAdd(double scale,
                                              const InterpolableValue& other) {
  DCHECK(AreCompatible(*this, other));
  if (length_) {
    length_->ScaleAndAdd(scale, *From(other).length_);
  }
}

}  // namespace mitto
