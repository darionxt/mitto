// Copyright (C) 2011 Apple Inc.  All rights reserved.
// Copyright (C) 2008 Apple Inc.  All rights reserved.
// Copyright (C) 2015 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2006 Rob Buis <buis@kde.org>
//           (C) 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2008 Apple Inc. All rights reserved.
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
//
// Copyright 2023 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// Copyright (C) 2008 Apple Inc.  All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/css_crossfade_value.cc
// Upstream: third_party/blink/renderer/core/css/css_cursor_image_value.cc
// Upstream: third_party/blink/renderer/core/css/css_gradient_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_set_option_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_set_type_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_set_value.cc
// Upstream: third_party/blink/renderer/core/css/css_paint_value.cc
// Upstream: third_party/blink/renderer/core/css/css_reflect_value.cc

#include "mitto/css/css_image_values.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/values_equivalent.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

// kInvalid for null too.
CssValueId KeywordOf(const CssValue* value) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(value);
  return identifier ? identifier->value_id() : CssValueId::kInvalid;
}

bool IsLiteralOf(const CssPrimitiveValue& value, double number) {
  return !value.IsCalculated() && value.GetValueIfKnown() == number;
}

// 50% or `center`.
bool IsInTheMiddle(const CssValue& value) {
  const auto* const number = DynamicTo<CssNumericLiteralValue>(&value);
  return number ? number->IsPercentage() && number->DoubleValue() == 50
                : KeywordOf(&value) == CssValueId::kCenter;
}

void AppendSpaceIfNeeded(std::u16string& result) {
  if (!result.ends_with(u'(')) {
    result += u' ';
  }
}

void AppendCenter(const CssPosition& center, std::u16string& result) {
  if (!center.x || (IsInTheMiddle(*center.x) && IsInTheMiddle(*center.y))) {
    return;
  }
  AppendSpaceIfNeeded(result);
  result += u"at " + center.x->CssText() + u' ' + center.y->CssText();
}

}  // namespace

bool CssGradientValue::Stop::operator==(const Stop& other) const {
  return base::ValuesEquivalent(offset, other.offset) &&
         base::ValuesEquivalent(color, other.color);
}

CssGradientValue::Common::Common() = default;
CssGradientValue::Common::Common(const Common&) = default;
CssGradientValue::Common::Common(Common&&) = default;
CssGradientValue::Common::~Common() = default;

CssGradientValue::CssGradientValue(Type type, Common common)
    : CssValue(type), common_(std::move(common)) {}

CssGradientValue::~CssGradientValue() = default;

void CssGradientValue::AppendInterpolation(std::u16string& result) const {
  if (!interpolation()) {
    return;
  }
  const bool has_only_legacy_colors =
      std::ranges::all_of(Stops(), [](const Stop& stop) {
        const auto* const color = DynamicTo<CssColor>(stop.color);
        return !color ||
               Color::IsLegacyColorSpace(color->Value().GetColorSpace());
      });
  // The color space that the stops have without an `in`.
  if (interpolation()->color_space == (has_only_legacy_colors
                                           ? Color::ColorSpace::kSRGB
                                           : Color::ColorSpace::kOklab)) {
    return;
  }
  AppendSpaceIfNeeded(result);
  result += u"in " + base::ASCIIToUTF16(Color::SerializeInterpolationSpace(
                         interpolation()->color_space, interpolation()->hue));
}

void CssGradientValue::AppendStops(std::u16string& result) const {
  for (const Stop& stop : Stops()) {
    if (!result.ends_with(u'(')) {
      result += u", ";
    }
    if (stop.color) {
      result += stop.color->CssText();
    }
    if (stop.color && stop.offset) {
      result += u' ';
    }
    if (stop.offset) {
      result += stop.offset->CssText();
    }
  }
}

CssLinearGradientValue::CssLinearGradientValue(bool is_prefixed,
                                               Direction direction,
                                               Common common)
    : CssGradientValue(Type::kLinearGradient, std::move(common)),
      is_prefixed_(is_prefixed),
      direction_(std::move(direction)) {}

CssLinearGradientValue::~CssLinearGradientValue() = default;

std::u16string CssLinearGradientValue::CssText() const {
  std::u16string result;
  if (is_prefixed_) {
    result += u"-webkit-";
  }
  result += IsRepeating() ? u"repeating-linear-gradient(" : u"linear-gradient(";

  const auto& [angle, side_x, side_y] = direction_;
  if (angle) {
    // To the bottom is what a gradient goes to anyway.
    if (is_prefixed_ || !IsLiteralOf(*angle, 180)) {
      result += angle->CssText();
    }
  } else if (is_prefixed_ || side_x ||
             (side_y && side_y->value_id() != CssValueId::kBottom)) {
    if (!is_prefixed_) {
      result += u"to";
    }
    for (const CssIdentifierValue* side : {side_x.get(), side_y.get()}) {
      if (side) {
        AppendSpaceIfNeeded(result);
        result += side->CssText();
      }
    }
  }
  // As in Blink, whose text leaves the color space out after a prefix.
  if (!is_prefixed_) {
    AppendInterpolation(result);
  }
  AppendStops(result);
  return result + u')';
}

bool CssLinearGradientValue::EqualsSameType(const CssValue& other) const {
  const auto& gradient = To<CssLinearGradientValue>(other);
  return is_prefixed_ == gradient.is_prefixed_ && HasSameCommon(gradient) &&
         base::ValuesEquivalent(direction_.angle, gradient.direction_.angle) &&
         base::ValuesEquivalent(direction_.side_x,
                                gradient.direction_.side_x) &&
         base::ValuesEquivalent(direction_.side_y, gradient.direction_.side_y);
}

CssRadialGradientValue::CssRadialGradientValue(bool is_prefixed,
                                               EndingShape ending_shape,
                                               CssPosition center,
                                               Common common)
    : CssGradientValue(Type::kRadialGradient, std::move(common)),
      is_prefixed_(is_prefixed),
      ending_shape_(std::move(ending_shape)),
      center_(std::move(center)) {}

CssRadialGradientValue::~CssRadialGradientValue() = default;

std::u16string CssRadialGradientValue::CssText() const {
  if (is_prefixed_) {
    return PrefixedCssText();
  }
  std::u16string result =
      IsRepeating() ? u"repeating-radial-gradient(" : u"radial-gradient(";
  const auto& [shape, size_keyword, size_x, size_y] = ending_shape_;
  // Sizes tell a circle from an ellipse by their number.
  if (KeywordOf(shape.get()) == CssValueId::kCircle &&
      (size_keyword || !size_x)) {
    result += u"circle";
  }
  if (size_keyword && size_keyword->value_id() != CssValueId::kFarthestCorner) {
    AppendSpaceIfNeeded(result);
    result += size_keyword->CssText();
  } else if (size_x) {
    AppendSpaceIfNeeded(result);
    result += size_x->CssText();
    if (size_y) {
      result += u' ' + size_y->CssText();
    }
  }
  AppendCenter(center_, result);
  AppendInterpolation(result);
  AppendStops(result);
  return result + u')';
}

std::u16string CssRadialGradientValue::PrefixedCssText() const {
  std::u16string result = IsRepeating() ? u"-webkit-repeating-radial-gradient("
                                        : u"-webkit-radial-gradient(";
  result += center_.x ? center_.x->CssText() + u' ' + center_.y->CssText()
                      : u"center";
  const auto& [shape, size_keyword, size_x, size_y] = ending_shape_;
  if (shape || size_keyword) {
    result += u", " + (shape ? shape->CssText() : u"ellipse") + u' ' +
              (size_keyword ? size_keyword->CssText() : u"cover");
  } else if (size_x && size_y) {
    result += u", " + size_x->CssText() + u' ' + size_y->CssText();
  }
  AppendStops(result);
  return result + u')';
}

bool CssRadialGradientValue::EqualsSameType(const CssValue& other) const {
  const auto& gradient = To<CssRadialGradientValue>(other);
  // As in Blink, -webkit-radial-gradient() can be equal to radial-gradient().
  if (!HasSameCommon(gradient) || center_ != gradient.center_) {
    return false;
  }
  const EndingShape& shape1 = ending_shape_;
  const EndingShape& shape2 = gradient.ending_shape_;
  if (shape1.size_x) {
    return base::ValuesEquivalent(shape1.size_x, shape2.size_x) &&
           base::ValuesEquivalent(shape1.size_y, shape2.size_y);
  }
  const auto are_equal = [](const scoped_refptr<const CssIdentifierValue>& a,
                            const scoped_refptr<const CssIdentifierValue>& b,
                            CssValueId initial) {
    return (a ? a->value_id() : initial) == (b ? b->value_id() : initial);
  };
  return !shape2.size_x &&
         are_equal(shape1.size_keyword, shape2.size_keyword,
                   CssValueId::kFarthestCorner) &&
         are_equal(shape1.shape, shape2.shape, CssValueId::kEllipse);
}

CssConicGradientValue::CssConicGradientValue(
    scoped_refptr<const CssPrimitiveValue> from_angle,
    CssPosition center,
    Common common)
    : CssGradientValue(Type::kConicGradient, std::move(common)),
      from_angle_(std::move(from_angle)),
      center_(std::move(center)) {}

CssConicGradientValue::~CssConicGradientValue() = default;

std::u16string CssConicGradientValue::CssText() const {
  std::u16string result =
      IsRepeating() ? u"repeating-conic-gradient(" : u"conic-gradient(";
  if (from_angle_ && !IsLiteralOf(*from_angle_, 0)) {
    result += u"from " + from_angle_->CssText();
  }
  AppendCenter(center_, result);
  AppendInterpolation(result);
  AppendStops(result);
  return result + u')';
}

bool CssConicGradientValue::EqualsSameType(const CssValue& other) const {
  const auto& gradient = To<CssConicGradientValue>(other);
  return HasSameCommon(gradient) && center_ == gradient.center_ &&
         base::ValuesEquivalent(from_angle_, gradient.from_angle_);
}

bool CssDeprecatedGradientValue::End::operator==(const End& other) const {
  return point == other.point && base::ValuesEquivalent(radius, other.radius);
}

CssDeprecatedGradientValue::CssDeprecatedGradientValue(
    End first,
    End second,
    std::vector<CssGradientValue::Stop> stops)
    : CssValue(Type::kDeprecatedGradient),
      first_(std::move(first)),
      second_(std::move(second)),
      stops_(std::move(stops)) {
  CHECK_EQ(!first_.radius, !second_.radius);
}

CssDeprecatedGradientValue::~CssDeprecatedGradientValue() = default;

std::u16string CssDeprecatedGradientValue::CssText() const {
  std::u16string result =
      first_.radius ? u"-webkit-gradient(radial" : u"-webkit-gradient(linear";
  for (const End* end : {&first_, &second_}) {
    result += u", " + end->point.x->CssText() + u' ' + end->point.y->CssText();
    if (end->radius) {
      result += u", " + end->radius->CssText();
    }
  }
  for (const CssGradientValue::Stop& stop : stops_) {
    const std::optional<double> offset = stop.offset->GetValueIfKnown();
    if (offset == 0) {
      result += u", from(";
    } else if (offset == 1) {
      result += u", to(";
    } else {
      result += u", color-stop(" + stop.offset->CssText() + u", ";
    }
    result += stop.color->CssText() + u')';
  }
  return result + u')';
}

bool CssDeprecatedGradientValue::EqualsSameType(const CssValue& other) const {
  const auto& gradient = To<CssDeprecatedGradientValue>(other);
  return first_ == gradient.first_ && second_ == gradient.second_ &&
         stops_ == gradient.stops_;
}

CssColorImageValue::CssColorImageValue(scoped_refptr<const CssValue> color)
    : CssValue(Type::kColorImage), color_(std::move(color)) {}

CssColorImageValue::~CssColorImageValue() = default;

std::u16string CssColorImageValue::CssText() const {
  return u"image(" + color_->CssText() + u')';
}

bool CssColorImageValue::EqualsSameType(const CssValue& other) const {
  return *color_ == *To<CssColorImageValue>(other).color_;
}

CssCrossfadeValue::CssCrossfadeValue(
    Syntax syntax,
    scoped_refptr<const CssValue> from,
    scoped_refptr<const CssValue> to,
    scoped_refptr<const CssPrimitiveValue> percentage)
    : CssValue(Type::kCrossfade),
      syntax_(syntax),
      from_(std::move(from)),
      to_(std::move(to)),
      percentage_(std::move(percentage)) {}

CssCrossfadeValue::~CssCrossfadeValue() = default;

std::u16string CssCrossfadeValue::CssText() const {
  if (syntax_ == Syntax::kStandard) {
    return u"cross-fade(" + from_->CssText() + u' ' + percentage_->CssText() +
           u", " + to_->CssText() + u')';
  }
  return u"-webkit-cross-fade(" + from_->CssText() + u", " + to_->CssText() +
         u", " + percentage_->CssText() + u')';
}

bool CssCrossfadeValue::EqualsSameType(const CssValue& other) const {
  const auto& crossfade = To<CssCrossfadeValue>(other);
  return syntax_ == crossfade.syntax_ && *from_ == *crossfade.from_ &&
         *to_ == *crossfade.to_ && *percentage_ == *crossfade.percentage_;
}

CssPaintValue::CssPaintValue(scoped_refptr<const CssCustomIdentValue> name)
    : CssValue(Type::kPaint), name_(std::move(name)) {}

CssPaintValue::~CssPaintValue() = default;

std::u16string CssPaintValue::CssText() const {
  return u"paint(" + name_->CssText() + u')';
}

bool CssPaintValue::EqualsSameType(const CssValue& other) const {
  return *name_ == *To<CssPaintValue>(other).name_;
}

bool CssImageSetValue::Option::operator==(const Option& other) const {
  return *image == *other.image && *resolution == *other.resolution &&
         type == other.type;
}

std::u16string CssImageSetValue::Option::CssText() const {
  std::u16string result = image->CssText() + u' ' + resolution->CssText();
  if (type) {
    result += u" type(";
    SerializeString(*type, result);
    result += u')';
  }
  return result;
}

CssImageSetValue::CssImageSetValue(std::vector<Option> options)
    : CssValue(Type::kImageSet), options_(std::move(options)) {}

CssImageSetValue::~CssImageSetValue() = default;

std::u16string CssImageSetValue::CssText() const {
  std::u16string result = u"image-set(";
  std::u16string_view separator;
  for (const Option& option : options_) {
    result += separator;
    result += option.CssText();
    separator = u", ";
  }
  return result + u')';
}

bool CssImageSetValue::EqualsSameType(const CssValue& other) const {
  return options_ == To<CssImageSetValue>(other).options_;
}

CssImageSetOptionValue::CssImageSetOptionValue(CssImageSetValue::Option option)
    : CssValue(Type::kImageSetOption), option_(std::move(option)) {}

CssImageSetOptionValue::~CssImageSetOptionValue() = default;

std::u16string CssImageSetOptionValue::CssText() const {
  return option_.CssText();
}

bool CssImageSetOptionValue::EqualsSameType(const CssValue& other) const {
  return option_ == To<CssImageSetOptionValue>(other).option_;
}

CssCursorImageValue::CssCursorImageValue(scoped_refptr<const CssValue> image,
                                         std::optional<HotSpot> hot_spot)
    : CssValue(Type::kCursorImage),
      image_(std::move(image)),
      hot_spot_(hot_spot) {}

CssCursorImageValue::~CssCursorImageValue() = default;

std::u16string CssCursorImageValue::CssText() const {
  std::u16string result = image_->CssText();
  if (hot_spot_) {
    result += u' ' + base::NumberToString16(hot_spot_->x) + u' ' +
              base::NumberToString16(hot_spot_->y);
  }
  return result;
}

bool CssCursorImageValue::EqualsSameType(const CssValue& other) const {
  const auto& cursor = To<CssCursorImageValue>(other);
  return hot_spot_ == cursor.hot_spot_ && *image_ == *cursor.image_;
}

CssReflectValue::CssReflectValue(CssValueId direction,
                                 scoped_refptr<const CssPrimitiveValue> offset,
                                 scoped_refptr<const CssValue> mask)
    : CssValue(Type::kReflect),
      direction_(direction),
      offset_(std::move(offset)),
      mask_(std::move(mask)) {}

CssReflectValue::~CssReflectValue() = default;

std::u16string CssReflectValue::CssText() const {
  std::u16string result =
      base::ASCIIToUTF16(CssValueName(direction_)) + u' ' + offset_->CssText();
  if (mask_) {
    result += u' ' + mask_->CssText();
  }
  return result;
}

bool CssReflectValue::EqualsSameType(const CssValue& other) const {
  const auto& reflect = To<CssReflectValue>(other);
  return direction_ == reflect.direction_ && *offset_ == *reflect.offset_ &&
         base::ValuesEquivalent(mask_, reflect.mask_);
}

}  // namespace mitto
