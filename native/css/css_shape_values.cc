// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_basic_shape_values.cc
// Upstream: third_party/blink/renderer/core/css/css_path_value.cc
// Upstream: third_party/blink/renderer/core/css/css_ray_value.cc
// Upstream: third_party/blink/renderer/core/css/css_shape_value.cc

#include "mitto/css/css_shape_values.h"

#include <stddef.h>

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_identifier_value.h"

namespace mitto {

namespace {

std::u16string NameOf(CssValueId id) {
  return base::ASCIIToUTF16(CssValueName(id));
}

bool IsKeyword(const CssValue& value, CssValueId id) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == id;
}

// A literal 0 of any unit.
bool IsLiteralZero(const CssValue& value) {
  const auto* const number = DynamicTo<CssNumericLiteralValue>(&value);
  return number && number->DoubleValue() == 0;
}

bool IsZeroPx(const CssValue& value) {
  return IsLiteralZero(value) &&
         To<CssNumericLiteralValue>(value).unit() == CssUnit::kPixels;
}

// " at 1px 2px", or nothing without a position. `result` ends with a "(" or
// with what comes before the position.
void AppendCenter(const CssPosition& center, std::u16string& result) {
  if (!center.IsExplicit()) {
    return;
  }
  if (!result.ends_with(u'(')) {
    result += u' ';
  }
  result += u"at " + center.x->CssText() + u' ' + center.y->CssText();
}

// The four values without the last ones that the others imply.
std::vector<std::u16string> ShortestFour(
    const std::array<const CssValue*, 4>& values) {
  size_t count = 4;
  if (*values[3] == *values[1]) {
    count = 3;
    if (*values[2] == *values[0]) {
      count = *values[1] == *values[0] ? 1 : 2;
    }
  }
  std::vector<std::u16string> result;
  for (size_t i = 0; i < count; ++i) {
    result.push_back(values[i]->CssText());
  }
  return result;
}

void AppendWithSpaces(const std::vector<std::u16string>& texts,
                      std::u16string& result) {
  for (const std::u16string& text : texts) {
    if (!result.ends_with(u'(')) {
      result += u' ';
    }
    result += text;
  }
}

void AppendRadii(const CssRectangleValue::Radii& radii,
                 std::u16string& result) {
  std::array<const CssValue*, 4> horizontal;
  std::array<const CssValue*, 4> vertical;
  for (size_t i = 0; i < radii.size(); ++i) {
    horizontal[i] = &radii[i]->First();
    vertical[i] = &radii[i]->Second();
  }
  const bool are_equal = std::ranges::equal(
      horizontal, vertical,
      [](const CssValue* a, const CssValue* b) { return *a == *b; });
  const std::vector<std::u16string> texts = ShortestFour(horizontal);
  if (are_equal && texts.size() == 1 && IsZeroPx(*horizontal[0])) {
    return;
  }
  result += u" round";
  AppendWithSpaces(texts, result);
  if (!are_equal) {
    result += u" /";
    AppendWithSpaces(ShortestFour(vertical), result);
  }
}

std::u16string_view StartOf(SvgPathCommand command) {
  switch (command) {
    case SvgPathCommand::kUnknown:
    case SvgPathCommand::kClosePath:
      NOTREACHED();
    case SvgPathCommand::kMoveToAbs:
      return u"move to ";
    case SvgPathCommand::kMoveToRel:
      return u"move by ";
    case SvgPathCommand::kLineToAbs:
      return u"line to ";
    case SvgPathCommand::kLineToRel:
      return u"line by ";
    case SvgPathCommand::kLineToHorizontalAbs:
      return u"hline to ";
    case SvgPathCommand::kLineToHorizontalRel:
      return u"hline by ";
    case SvgPathCommand::kLineToVerticalAbs:
      return u"vline to ";
    case SvgPathCommand::kLineToVerticalRel:
      return u"vline by ";
    case SvgPathCommand::kCurveToCubicAbs:
    case SvgPathCommand::kCurveToQuadraticAbs:
      return u"curve to ";
    case SvgPathCommand::kCurveToCubicRel:
    case SvgPathCommand::kCurveToQuadraticRel:
      return u"curve by ";
    case SvgPathCommand::kCurveToCubicSmoothAbs:
    case SvgPathCommand::kCurveToQuadraticSmoothAbs:
      return u"smooth to ";
    case SvgPathCommand::kCurveToCubicSmoothRel:
    case SvgPathCommand::kCurveToQuadraticSmoothRel:
      return u"smooth by ";
    case SvgPathCommand::kArcAbs:
      return u"arc to ";
    case SvgPathCommand::kArcRel:
      return u"arc by ";
  }
}

}  // namespace

bool CssPosition::operator==(const CssPosition& other) const {
  return base::ValuesEquivalent(x, other.x) &&
         base::ValuesEquivalent(y, other.y) && is_implied == other.is_implied;
}

CssCircleValue::CssCircleValue(scoped_refptr<const CssValue> radius,
                               CssPosition center)
    : CssValue(Type::kCircle),
      radius_(std::move(radius)),
      center_(std::move(center)) {}

CssCircleValue::~CssCircleValue() = default;

std::u16string CssCircleValue::CssText() const {
  std::u16string result = u"circle(";
  if (radius_ && !IsKeyword(*radius_, CssValueId::kClosestSide)) {
    result += radius_->CssText();
  }
  AppendCenter(center_, result);
  return result + u')';
}

bool CssCircleValue::EqualsSameType(const CssValue& other) const {
  const auto& circle = To<CssCircleValue>(other);
  return base::ValuesEquivalent(radius_, circle.radius_) &&
         center_ == circle.center_;
}

CssEllipseValue::CssEllipseValue(scoped_refptr<const CssValue> radius_x,
                                 scoped_refptr<const CssValue> radius_y,
                                 CssPosition center)
    : CssValue(Type::kEllipse),
      radius_x_(std::move(radius_x)),
      radius_y_(std::move(radius_y)),
      center_(std::move(center)) {
  CHECK_EQ(!radius_x_, !radius_y_);
}

CssEllipseValue::~CssEllipseValue() = default;

std::u16string CssEllipseValue::CssText() const {
  std::u16string result = u"ellipse(";
  if (radius_x_ && !(IsKeyword(*radius_x_, CssValueId::kClosestSide) &&
                     IsKeyword(*radius_y_, CssValueId::kClosestSide))) {
    result += radius_x_->CssText() + u' ' + radius_y_->CssText();
  }
  AppendCenter(center_, result);
  return result + u')';
}

bool CssEllipseValue::EqualsSameType(const CssValue& other) const {
  const auto& ellipse = To<CssEllipseValue>(other);
  return base::ValuesEquivalent(radius_x_, ellipse.radius_x_) &&
         base::ValuesEquivalent(radius_y_, ellipse.radius_y_) &&
         center_ == ellipse.center_;
}

CssPolygonValue::CssPolygonValue(
    WindRule wind_rule,
    scoped_refptr<const CssPrimitiveValue> rounding_radius,
    std::vector<CssPosition> points)
    : CssValue(Type::kPolygon),
      wind_rule_(wind_rule),
      rounding_radius_(std::move(rounding_radius)),
      points_(std::move(points)) {}

CssPolygonValue::~CssPolygonValue() = default;

std::u16string CssPolygonValue::CssText() const {
  std::u16string prefix;
  if (wind_rule_ == WindRule::kEvenOdd) {
    prefix = u"evenodd";
  }
  if (rounding_radius_ && !IsLiteralZero(*rounding_radius_)) {
    if (!prefix.empty()) {
      prefix += u' ';
    }
    prefix += u"round " + rounding_radius_->CssText();
  }
  std::u16string result = u"polygon(" + prefix;
  bool needs_comma = !prefix.empty();
  for (const CssPosition& point : points_) {
    if (needs_comma) {
      result += u", ";
    }
    needs_comma = true;
    result += point.x->CssText() + u' ' + point.y->CssText();
  }
  return result + u')';
}

bool CssPolygonValue::EqualsSameType(const CssValue& other) const {
  const auto& polygon = To<CssPolygonValue>(other);
  return wind_rule_ == polygon.wind_rule_ &&
         base::ValuesEquivalent(rounding_radius_, polygon.rounding_radius_) &&
         points_ == polygon.points_;
}

CssRectangleValue::CssRectangleValue(
    Function function,
    std::array<scoped_refptr<const CssValue>, 4> values,
    std::optional<Radii> radii)
    : CssValue(Type::kRectangle),
      function_(function),
      values_(std::move(values)),
      radii_(std::move(radii)) {}

CssRectangleValue::~CssRectangleValue() = default;

std::u16string CssRectangleValue::CssText() const {
  std::u16string result;
  switch (function_) {
    case Function::kInset:
      result = u"inset(";
      AppendWithSpaces(ShortestFour({values_[0].get(), values_[1].get(),
                                     values_[2].get(), values_[3].get()}),
                       result);
      break;
    case Function::kRect:
    case Function::kXywh:
      result = function_ == Function::kRect ? u"rect(" : u"xywh(";
      AppendWithSpaces({values_[0]->CssText(), values_[1]->CssText(),
                        values_[2]->CssText(), values_[3]->CssText()},
                       result);
      break;
  }
  if (radii_) {
    AppendRadii(*radii_, result);
  }
  return result + u')';
}

bool CssRectangleValue::EqualsSameType(const CssValue& other) const {
  const auto& rectangle = To<CssRectangleValue>(other);
  if (function_ != rectangle.function_ ||
      radii_.has_value() != rectangle.radii_.has_value()) {
    return false;
  }
  const auto are_equal = [](const auto& a, const auto& b) { return *a == *b; };
  return std::ranges::equal(values_, rectangle.values_, are_equal) &&
         (!radii_ || std::ranges::equal(*radii_, *rectangle.radii_, are_equal));
}

CssPathValue::CssPathValue(SvgPath path,
                           WindRule wind_rule,
                           Serialization serialization)
    : CssValue(Type::kPath),
      path_(std::move(path)),
      wind_rule_(wind_rule),
      serialization_(serialization) {}

CssPathValue::~CssPathValue() = default;

std::u16string CssPathValue::CssText() const {
  return (wind_rule_ == WindRule::kEvenOdd ? u"path(evenodd, \"" : u"path(\"") +
         (serialization_ == Serialization::kAbsolute
              ? SvgPathText(AbsoluteSvgPath(path_))
              : SvgPathText(path_)) +
         u"\")";
}

bool CssPathValue::EqualsSameType(const CssValue& other) const {
  const auto& path = To<CssPathValue>(other);
  return wind_rule_ == path.wind_rule_ && path_ == path.path_;
}

bool CssShapeCommand::ControlPoint::operator==(
    const ControlPoint& other) const {
  return origin == other.origin && base::ValuesEquivalent(point, other.point);
}

bool CssShapeCommand::Arc::operator==(const Arc& other) const {
  return base::ValuesEquivalent(angle, other.angle) &&
         base::ValuesEquivalent(radius, other.radius) &&
         base::ValuesEquivalent(added_radius, other.added_radius) &&
         is_large == other.is_large && is_clockwise == other.is_clockwise;
}

CssShapeCommand::CssShapeCommand() = default;
CssShapeCommand::CssShapeCommand(const CssShapeCommand&) = default;
CssShapeCommand& CssShapeCommand::operator=(const CssShapeCommand&) = default;
CssShapeCommand::~CssShapeCommand() = default;

bool CssShapeCommand::operator==(const CssShapeCommand& other) const {
  return type == other.type &&
         base::ValuesEquivalent(end_point, other.end_point) &&
         control_points == other.control_points && arc == other.arc;
}

std::u16string CssShapeCommand::CssText() const {
  if (type == SvgPathCommand::kClosePath) {
    return u"close";
  }
  std::u16string result(StartOf(type));
  result += end_point->CssText();

  // A control point that does not say what it is relative to goes from where
  // the curve starts after `by`, and from the shape's origin after `to`.
  const bool is_relative = type == SvgPathCommand::kCurveToCubicRel ||
                           type == SvgPathCommand::kCurveToQuadraticRel ||
                           type == SvgPathCommand::kCurveToCubicSmoothRel;
  std::u16string_view separator = u" with ";
  for (const ControlPoint& control_point : control_points) {
    result += separator;
    result += control_point.point->CssText();
    if (control_point.origin !=
        (is_relative ? CssValueId::kStart : CssValueId::kOrigin)) {
      result += u" from " + NameOf(control_point.origin);
    }
    separator = u" / ";
  }

  if (type == SvgPathCommand::kArcAbs || type == SvgPathCommand::kArcRel) {
    result += u" of " + arc.radius->CssText();
    if (arc.is_clockwise) {
      result += u" cw";
    }
    if (arc.is_large) {
      result += u" large";
    }
    if (!IsLiteralZero(*arc.angle)) {
      result += u" rotate " + arc.angle->CssText();
    }
  }
  return result;
}

CssShapeValue::CssShapeValue(WindRule wind_rule,
                             scoped_refptr<const CssValuePair> origin,
                             std::vector<CssShapeCommand> commands,
                             Phase phase)
    : CssValue(Type::kShape),
      wind_rule_(wind_rule),
      origin_(std::move(origin)),
      commands_(std::move(commands)),
      phase_(phase) {
  CHECK(!commands_.empty());
}

CssShapeValue::~CssShapeValue() = default;

std::u16string CssShapeValue::CssText() const {
  std::u16string result = wind_rule_ == WindRule::kEvenOdd
                              ? u"shape(evenodd from "
                              : u"shape(from ";
  result += origin_->CssText();
  for (const CssShapeCommand& command : commands_) {
    result += u", " + command.CssText();
  }
  return result + u')';
}

bool CssShapeValue::EqualsSameType(const CssValue& other) const {
  const auto& shape = To<CssShapeValue>(other);
  return this == &shape ||
         (phase_ == Phase::kComputed && shape.phase_ == Phase::kComputed &&
          wind_rule_ == shape.wind_rule_ && *origin_ == *shape.origin_ &&
          commands_ == shape.commands_);
}

CssRayValue::CssRayValue(scoped_refptr<const CssPrimitiveValue> angle,
                         CssValueId size,
                         bool contain,
                         CssPosition center)
    : CssValue(Type::kRay),
      angle_(std::move(angle)),
      size_(size),
      contain_(contain),
      center_(std::move(center)) {}

CssRayValue::~CssRayValue() = default;

std::u16string CssRayValue::CssText() const {
  std::u16string result = u"ray(" + angle_->CssText();
  if (size_ != CssValueId::kClosestSide) {
    result += u' ' + NameOf(size_);
  }
  if (contain_) {
    result += u" contain";
  }
  AppendCenter(center_, result);
  return result + u')';
}

bool CssRayValue::EqualsSameType(const CssValue& other) const {
  const auto& ray = To<CssRayValue>(other);
  return *angle_ == *ray.angle_ && size_ == ray.size_ &&
         contain_ == ray.contain_ && center_ == ray.center_;
}

}  // namespace mitto
