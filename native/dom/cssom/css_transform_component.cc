// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_transform_component.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_matrix_component.h"
#include "mitto/bindings/v8_css_perspective.h"
#include "mitto/bindings/v8_css_rotate.h"
#include "mitto/bindings/v8_css_scale.h"
#include "mitto/bindings/v8_css_skew.h"
#include "mitto/bindings/v8_css_skew_x.h"
#include "mitto/bindings/v8_css_skew_y.h"
#include "mitto/bindings/v8_css_transform_component.h"
#include "mitto/bindings/v8_css_translate.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/dom/cssom/css_keyword_value.h"
#include "mitto/dom/cssom/css_numeric_value_type.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/dom/dom_matrix.h"
#include "mitto/dom/dom_matrix_read_only.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

using BaseType = CSSNumericValueType::BaseType;

bool IsLengthOrPercentage(const CSSNumericValue& value) {
  return value.NumericType().MatchesBaseTypePercentage(BaseType::kLength);
}

bool IsLength(const CSSNumericValue& value) {
  return value.NumericType().MatchesBaseType(BaseType::kLength);
}

bool IsAngle(const CSSNumericValue& value) {
  return value.NumericType().MatchesBaseType(BaseType::kAngle);
}

bool IsNumber(const CSSNumericValue& value) {
  return value.NumericType().MatchesNumber();
}

// Like IsNumber(), but a calculation must have a node whose unit is known to be
// a number, which the type alone does not say.
bool IsScale(const CSSNumericValue& value) {
  if (value.GetKind() == CSSStyleValue::Kind::kUnit) {
    return IsNumber(value);
  }
  const std::shared_ptr<CssMathNode> node = value.ToMathNode();
  if (!node) {
    return false;
  }
  const CssUnit unit = ResolvedMathUnit(*node);
  return unit == CssUnit::kNumber || unit == CssUnit::kInteger;
}

// The function of `arguments`, or null if CSS has no text for one of them.
scoped_refptr<const CssValue> Function(
    CssValueId name,
    std::initializer_list<const CSSNumericValue*> arguments) {
  CssValueList::Values values;
  for (const CSSNumericValue* const argument : arguments) {
    values.push_back(argument->ToCssValue());
    if (!values.back()) {
      return nullptr;
    }
  }
  return base::MakeRefCounted<CssFunctionValue>(
      name, CssValueList::Separator::kComma, std::move(values));
}

// What a CSSPerspective holds for `length`, or null after an exception.
CSSStyleValue* PerspectiveLength(const CSSPerspectiveValue& length,
                                 bindings::ExceptionState& exception_state) {
  if (CSSNumericValue* const* const numeric =
          std::get_if<CSSNumericValue*>(&length)) {
    if (IsLength(**numeric)) {
      return *numeric;
    }
  } else {
    const std::u16string* const text = std::get_if<std::u16string>(&length);
    CSSKeywordValue* const keyword =
        text ? bindings::MakeGarbageCollected<CSSKeywordValue>(*text)
             : std::get<CSSKeywordValue*>(length);
    if (keyword->KeywordId() == CssValueId::kNone) {
      return keyword;
    }
  }
  exception_state.ThrowTypeError("Must pass length or none to CSSPerspective");
  return nullptr;
}

// What `value` is in `unit`, for a matrix. Without a value, such as for a
// length that depends on a font, throws a TypeError of `message`. Blink leaves
// out the check for an angle, and stops its renderer at one without a value.
std::optional<double> NumberInUnit(const CSSNumericValue& value,
                                   CssUnit unit,
                                   std::string_view message,
                                   bindings::ExceptionState& exception_state) {
  const CSSUnitValue* const converted = value.ToUnit(unit);
  if (!converted) {
    exception_state.ThrowTypeError(message);
    return std::nullopt;
  }
  return converted->Value();
}

constexpr std::string_view kNoPixels =
    "Cannot create matrix if units are not compatible with px";
constexpr std::string_view kNoUnitValue =
    "Cannot create matrix if units cannot be converted to CSSUnitValue";
constexpr std::string_view kNoNumbers =
    "Cannot create matrix if values are not numbers";

// Whether `function` is one of three dimensions by its name.
bool Is3DFunction(CssValueId function) {
  switch (function) {
    case CssValueId::kRotate3d:
    case CssValueId::kRotateX:
    case CssValueId::kRotateY:
    case CssValueId::kRotateZ:
    case CssValueId::kScale3d:
    case CssValueId::kScaleZ:
    case CssValueId::kTranslate3d:
    case CssValueId::kTranslateZ:
      return true;
    default:
      return false;
  }
}

}  // namespace

// static
CSSTransformComponent* CSSTransformComponent::FromCssValue(
    const CssValue& value) {
  const auto* const function = DynamicTo<CssFunctionValue>(&value);
  if (!function || function->empty()) {
    return nullptr;
  }
  const CssValueId type = function->FunctionType();
  if (type == CssValueId::kMatrix || type == CssValueId::kMatrix3d) {
    return CSSMatrixComponent::FromCssValue(*function);
  }
  if (function->size() > 4) {
    return nullptr;
  }
  if (type == CssValueId::kPerspective &&
      IsA<CssIdentifierValue>(function->First())) {
    return bindings::MakeGarbageCollected<CSSPerspective>(
        CSSKeywordValue::FromCssValue(function->First()));
  }
  std::array<CSSNumericValue*, 4> arguments{};
  for (size_t i = 0; i < function->size(); ++i) {
    const auto* const argument =
        DynamicTo<CssPrimitiveValue>(&function->Item(i));
    arguments[i] =
        argument ? CSSNumericValue::FromCssValue(*argument) : nullptr;
    if (!arguments[i]) {
      return nullptr;
    }
  }
  const auto& [first, second, third, fourth] = arguments;
  const bool is_2d = !Is3DFunction(type);
  const auto number = [](double number) {
    return CSSUnitValue::Create(number);
  };
  const auto no_length = [] {
    return CSSUnitValue::Create(0, CssUnit::kPixels);
  };
  const auto translate = [is_2d](CSSNumericValue* x, CSSNumericValue* y,
                                 CSSNumericValue* z) {
    return bindings::MakeGarbageCollected<CSSTranslate>(x, y, z, is_2d);
  };
  const auto rotate = [is_2d](CSSNumericValue* x, CSSNumericValue* y,
                              CSSNumericValue* z, CSSNumericValue* angle) {
    return bindings::MakeGarbageCollected<CSSRotate>(x, y, z, angle, is_2d);
  };
  const auto scale = [is_2d](CSSNumericValue* x, CSSNumericValue* y,
                             CSSNumericValue* z) {
    return bindings::MakeGarbageCollected<CSSScale>(x, y, z, is_2d);
  };
  switch (type) {
    case CssValueId::kTranslate:
      return translate(first, second ? second : no_length(), no_length());
    case CssValueId::kTranslateX:
      return translate(first, no_length(), no_length());
    case CssValueId::kTranslateY:
      return translate(no_length(), first, no_length());
    case CssValueId::kTranslateZ:
      return translate(no_length(), no_length(), first);
    case CssValueId::kTranslate3d:
      return translate(first, second, third);
    case CssValueId::kRotate:
    case CssValueId::kRotateZ:
      return rotate(number(0), number(0), number(1), first);
    case CssValueId::kRotateX:
      return rotate(number(1), number(0), number(0), first);
    case CssValueId::kRotateY:
      return rotate(number(0), number(1), number(0), first);
    case CssValueId::kRotate3d:
      return rotate(first, second, third, fourth);
    case CssValueId::kScale:
      return scale(first, second ? second : first, number(1));
    case CssValueId::kScaleX:
      return scale(first, number(1), number(1));
    case CssValueId::kScaleY:
      return scale(number(1), first, number(1));
    case CssValueId::kScaleZ:
      return scale(number(1), number(1), first);
    case CssValueId::kScale3d:
      return scale(first, second, third);
    case CssValueId::kSkew:
      return bindings::MakeGarbageCollected<CSSSkew>(
          first, second ? second : CSSUnitValue::Create(0, CssUnit::kDegrees));
    case CssValueId::kSkewX:
      return bindings::MakeGarbageCollected<CSSSkewX>(first);
    case CssValueId::kSkewY:
      return bindings::MakeGarbageCollected<CSSSkewY>(first);
    case CssValueId::kPerspective:
      return bindings::MakeGarbageCollected<CSSPerspective>(first);
    default:
      return nullptr;
  }
}

CSSTransformComponent::CSSTransformComponent(bool is_2d) : is_2d_(is_2d) {}

CSSTransformComponent::~CSSTransformComponent() = default;

const bindings::WrapperTypeInfo* CSSTransformComponent::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSTransformComponent::kWrapperTypeInfo;
}

void CSSTransformComponent::SetIs2D(bool is_2d) {
  is_2d_ = is_2d;
}

std::u16string CSSTransformComponent::ToString() const {
  const scoped_refptr<const CssValue> value = ToCssValue();
  return value ? value->CssText() : std::u16string();
}

// static
CSSTranslate* CSSTranslate::Create(CSSNumericValue* x,
                                   CSSNumericValue* y,
                                   std::optional<CSSNumericValue*> z,
                                   bindings::ExceptionState& exception_state) {
  if (!IsLengthOrPercentage(*x) || !IsLengthOrPercentage(*y) ||
      (z && !IsLength(**z))) {
    exception_state.ThrowTypeError(
        z ? "Must pass length or percentage to X, Y and Z of CSSTranslate"
          : "Must pass length or percentage to X and Y of CSSTranslate");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSTranslate>(
      x, y, z.value_or(CSSUnitValue::Create(0, CssUnit::kPixels)),
      /*is_2d=*/!z);
}

CSSTranslate::CSSTranslate(CSSNumericValue* x,
                           CSSNumericValue* y,
                           CSSNumericValue* z,
                           bool is_2d)
    : CSSTransformComponent(is_2d), x_(x), y_(y), z_(z) {}

CSSTranslate::~CSSTranslate() = default;

const bindings::WrapperTypeInfo* CSSTranslate::GetWrapperTypeInfo() const {
  return &bindings::V8CSSTranslate::kWrapperTypeInfo;
}

void CSSTranslate::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(x_);
  visitor->Trace(y_);
  visitor->Trace(z_);
}

scoped_refptr<const CssValue> CSSTranslate::ToCssValue() const {
  return Is2D() ? Function(CssValueId::kTranslate, {X(), Y()})
                : Function(CssValueId::kTranslate3d, {X(), Y(), Z()});
}

DOMMatrix* CSSTranslate::ToMatrix(
    bindings::ExceptionState& exception_state) const {
  const std::optional<double> x =
      NumberInUnit(*x_, CssUnit::kPixels, kNoPixels, exception_state);
  if (!x) {
    return nullptr;
  }
  const std::optional<double> y =
      NumberInUnit(*y_, CssUnit::kPixels, kNoPixels, exception_state);
  if (!y) {
    return nullptr;
  }
  // One of two dimensions needs a z in pixels too, which it leaves out.
  const std::optional<double> z =
      NumberInUnit(*z_, CssUnit::kPixels, kNoPixels, exception_state);
  if (!z) {
    return nullptr;
  }
  return DOMMatrix::Create()->TranslateSelf(*x, *y, Is2D() ? 0 : *z);
}

void CSSTranslate::SetX(CSSNumericValue* x,
                        bindings::ExceptionState& exception_state) {
  if (!IsLengthOrPercentage(*x)) {
    exception_state.ThrowTypeError(
        "Must pass length or percentage to X of CSSTranslate");
    return;
  }
  x_ = x;
}

void CSSTranslate::SetY(CSSNumericValue* y,
                        bindings::ExceptionState& exception_state) {
  if (!IsLengthOrPercentage(*y)) {
    exception_state.ThrowTypeError(
        "Must pass length or percent to Y of CSSTranslate");
    return;
  }
  y_ = y;
}

void CSSTranslate::SetZ(CSSNumericValue* z,
                        bindings::ExceptionState& exception_state) {
  if (!IsLength(*z)) {
    exception_state.ThrowTypeError("Must pass length to Z of CSSTranslate");
    return;
  }
  z_ = z;
}

// static
CSSRotate* CSSRotate::Create(CSSNumericValue* angle,
                             bindings::ExceptionState& exception_state) {
  if (!IsAngle(*angle)) {
    exception_state.ThrowTypeError("Must pass an angle to CSSRotate");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSRotate>(
      CSSUnitValue::Create(0), CSSUnitValue::Create(0), CSSUnitValue::Create(1),
      angle, /*is_2d=*/true);
}

// static
CSSRotate* CSSRotate::Create(const CSSNumberish& x,
                             const CSSNumberish& y,
                             const CSSNumberish& z,
                             CSSNumericValue* angle,
                             bindings::ExceptionState& exception_state) {
  CSSNumericValue* const x_value = CSSNumericValue::FromNumberish(x);
  CSSNumericValue* const y_value = CSSNumericValue::FromNumberish(y);
  CSSNumericValue* const z_value = CSSNumericValue::FromNumberish(z);
  if (!IsNumber(*x_value) || !IsNumber(*y_value) || !IsNumber(*z_value)) {
    exception_state.ThrowTypeError("Must specify an number unit");
    return nullptr;
  }
  if (!IsAngle(*angle)) {
    exception_state.ThrowTypeError("Must pass an angle to CSSRotate");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSRotate>(x_value, y_value, z_value,
                                                   angle, /*is_2d=*/false);
}

CSSRotate::CSSRotate(CSSNumericValue* x,
                     CSSNumericValue* y,
                     CSSNumericValue* z,
                     CSSNumericValue* angle,
                     bool is_2d)
    : CSSTransformComponent(is_2d), x_(x), y_(y), z_(z), angle_(angle) {}

CSSRotate::~CSSRotate() = default;

const bindings::WrapperTypeInfo* CSSRotate::GetWrapperTypeInfo() const {
  return &bindings::V8CSSRotate::kWrapperTypeInfo;
}

void CSSRotate::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(x_);
  visitor->Trace(y_);
  visitor->Trace(z_);
  visitor->Trace(angle_);
}

scoped_refptr<const CssValue> CSSRotate::ToCssValue() const {
  return Is2D() ? Function(CssValueId::kRotate, {Angle()})
                : Function(CssValueId::kRotate3d,
                           {x_.Get(), y_.Get(), z_.Get(), Angle()});
}

DOMMatrix* CSSRotate::ToMatrix(
    bindings::ExceptionState& exception_state) const {
  std::array<double, 3> axis;
  const std::array<const CSSNumericValue*, 3> values = {x_.Get(), y_.Get(),
                                                        z_.Get()};
  for (size_t i = 0; i < values.size(); ++i) {
    const std::optional<double> number = NumberInUnit(
        *values[i], CssUnit::kNumber, kNoUnitValue, exception_state);
    if (!number) {
      return nullptr;
    }
    axis[i] = *number;
  }
  const std::optional<double> angle =
      NumberInUnit(*angle_, CssUnit::kDegrees, kNoUnitValue, exception_state);
  if (!angle) {
    return nullptr;
  }
  DOMMatrix* const matrix = DOMMatrix::Create();
  return Is2D()
             ? matrix->RotateAxisAngleSelf(0, 0, 1, *angle)
             : matrix->RotateAxisAngleSelf(axis[0], axis[1], axis[2], *angle);
}

void CSSRotate::SetAngle(CSSNumericValue* angle,
                         bindings::ExceptionState& exception_state) {
  if (!IsAngle(*angle)) {
    exception_state.ThrowTypeError("Must pass an angle to CSSRotate");
    return;
  }
  angle_ = angle;
}

void CSSRotate::SetX(const CSSNumberish& x,
                     bindings::ExceptionState& exception_state) {
  CSSNumericValue* const value = CSSNumericValue::FromNumberish(x);
  if (!IsNumber(*value)) {
    exception_state.ThrowTypeError("Must specify a number unit");
    return;
  }
  x_ = value;
}

void CSSRotate::SetY(const CSSNumberish& y,
                     bindings::ExceptionState& exception_state) {
  CSSNumericValue* const value = CSSNumericValue::FromNumberish(y);
  if (!IsNumber(*value)) {
    exception_state.ThrowTypeError("Must specify a number unit");
    return;
  }
  y_ = value;
}

void CSSRotate::SetZ(const CSSNumberish& z,
                     bindings::ExceptionState& exception_state) {
  CSSNumericValue* const value = CSSNumericValue::FromNumberish(z);
  if (!IsNumber(*value)) {
    exception_state.ThrowTypeError("Must specify a number unit");
    return;
  }
  z_ = value;
}

// static
CSSScale* CSSScale::Create(const CSSNumberish& x,
                           const CSSNumberish& y,
                           const std::optional<CSSNumberish>& z,
                           bindings::ExceptionState& exception_state) {
  CSSNumericValue* const x_value = CSSNumericValue::FromNumberish(x);
  CSSNumericValue* const y_value = CSSNumericValue::FromNumberish(y);
  CSSNumericValue* const z_value =
      z ? CSSNumericValue::FromNumberish(*z) : CSSUnitValue::Create(1);
  if (!IsScale(*x_value) || !IsScale(*y_value) || !IsScale(*z_value)) {
    exception_state.ThrowTypeError(z ? "Must specify a number for X, Y and Z"
                                     : "Must specify an number unit");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSScale>(x_value, y_value, z_value,
                                                  /*is_2d=*/!z);
}

CSSScale::CSSScale(CSSNumericValue* x,
                   CSSNumericValue* y,
                   CSSNumericValue* z,
                   bool is_2d)
    : CSSTransformComponent(is_2d), x_(x), y_(y), z_(z) {}

CSSScale::~CSSScale() = default;

const bindings::WrapperTypeInfo* CSSScale::GetWrapperTypeInfo() const {
  return &bindings::V8CSSScale::kWrapperTypeInfo;
}

void CSSScale::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(x_);
  visitor->Trace(y_);
  visitor->Trace(z_);
}

scoped_refptr<const CssValue> CSSScale::ToCssValue() const {
  return Is2D()
             ? Function(CssValueId::kScale, {x_.Get(), y_.Get()})
             : Function(CssValueId::kScale3d, {x_.Get(), y_.Get(), z_.Get()});
}

DOMMatrix* CSSScale::ToMatrix(bindings::ExceptionState& exception_state) const {
  std::array<double, 3> scale;
  const std::array<const CSSNumericValue*, 3> values = {x_.Get(), y_.Get(),
                                                        z_.Get()};
  for (size_t i = 0; i < values.size(); ++i) {
    const std::optional<double> number =
        NumberInUnit(*values[i], CssUnit::kNumber, kNoNumbers, exception_state);
    if (!number) {
      return nullptr;
    }
    scale[i] = *number;
  }
  return DOMMatrix::Create()->ScaleSelf(scale[0], scale[1],
                                        Is2D() ? 1 : scale[2], 0, 0, 0);
}

void CSSScale::SetX(const CSSNumberish& x,
                    bindings::ExceptionState& exception_state) {
  CSSNumericValue* const value = CSSNumericValue::FromNumberish(x);
  if (!IsScale(*value)) {
    exception_state.ThrowTypeError("Must specify a number unit");
    return;
  }
  x_ = value;
}

void CSSScale::SetY(const CSSNumberish& y,
                    bindings::ExceptionState& exception_state) {
  CSSNumericValue* const value = CSSNumericValue::FromNumberish(y);
  if (!IsScale(*value)) {
    exception_state.ThrowTypeError("Must specify a number unit");
    return;
  }
  y_ = value;
}

void CSSScale::SetZ(const CSSNumberish& z,
                    bindings::ExceptionState& exception_state) {
  CSSNumericValue* const value = CSSNumericValue::FromNumberish(z);
  if (!IsScale(*value)) {
    exception_state.ThrowTypeError("Must specify a number unit");
    return;
  }
  z_ = value;
}

// static
CSSSkew* CSSSkew::Create(CSSNumericValue* ax,
                         CSSNumericValue* ay,
                         bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ax) || !IsAngle(*ay)) {
    exception_state.ThrowTypeError("CSSSkew does not support non-angles");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSSkew>(ax, ay);
}

CSSSkew::CSSSkew(CSSNumericValue* ax, CSSNumericValue* ay)
    : CSSTransformComponent(/*is_2d=*/true), ax_(ax), ay_(ay) {}

CSSSkew::~CSSSkew() = default;

const bindings::WrapperTypeInfo* CSSSkew::GetWrapperTypeInfo() const {
  return &bindings::V8CSSSkew::kWrapperTypeInfo;
}

void CSSSkew::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(ax_);
  visitor->Trace(ay_);
}

scoped_refptr<const CssValue> CSSSkew::ToCssValue() const {
  scoped_refptr<const CssValue> skew =
      Function(CssValueId::kSkew, {Ax(), Ay()});
  const CSSUnitValue* const ay = CSSUnitValue::From(*ay_);
  return skew && ay && ay->Value() == 0 ? Function(CssValueId::kSkew, {Ax()})
                                        : skew;
}

DOMMatrix* CSSSkew::ToMatrix(bindings::ExceptionState& exception_state) const {
  const std::optional<double> ax =
      NumberInUnit(*ax_, CssUnit::kRadians, kNoUnitValue, exception_state);
  if (!ax) {
    return nullptr;
  }
  const std::optional<double> ay =
      NumberInUnit(*ay_, CssUnit::kRadians, kNoUnitValue, exception_state);
  if (!ay) {
    return nullptr;
  }
  DOMMatrix* const matrix = DOMMatrix::Create();
  matrix->SetM12(std::tan(*ay));
  matrix->SetM21(std::tan(*ax));
  return matrix;
}

void CSSSkew::SetIs2D(bool is_2d) {}

void CSSSkew::SetAx(CSSNumericValue* ax,
                    bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ax)) {
    exception_state.ThrowTypeError("Must specify an angle unit");
    return;
  }
  ax_ = ax;
}

void CSSSkew::SetAy(CSSNumericValue* ay,
                    bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ay)) {
    exception_state.ThrowTypeError("Must specify an angle unit");
    return;
  }
  ay_ = ay;
}

// static
CSSSkewX* CSSSkewX::Create(CSSNumericValue* ax,
                           bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ax)) {
    exception_state.ThrowTypeError("CSSSkewX does not support non-angles");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSSkewX>(ax);
}

CSSSkewX::CSSSkewX(CSSNumericValue* ax)
    : CSSTransformComponent(/*is_2d=*/true), ax_(ax) {}

CSSSkewX::~CSSSkewX() = default;

const bindings::WrapperTypeInfo* CSSSkewX::GetWrapperTypeInfo() const {
  return &bindings::V8CSSSkewX::kWrapperTypeInfo;
}

void CSSSkewX::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(ax_);
}

scoped_refptr<const CssValue> CSSSkewX::ToCssValue() const {
  return Function(CssValueId::kSkewX, {Ax()});
}

DOMMatrix* CSSSkewX::ToMatrix(bindings::ExceptionState& exception_state) const {
  const std::optional<double> ax =
      NumberInUnit(*ax_, CssUnit::kDegrees, kNoUnitValue, exception_state);
  return ax ? DOMMatrix::Create()->SkewXSelf(*ax) : nullptr;
}

void CSSSkewX::SetIs2D(bool is_2d) {}

void CSSSkewX::SetAx(CSSNumericValue* ax,
                     bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ax)) {
    exception_state.ThrowTypeError("Must specify an angle unit");
    return;
  }
  ax_ = ax;
}

// static
CSSSkewY* CSSSkewY::Create(CSSNumericValue* ay,
                           bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ay)) {
    exception_state.ThrowTypeError("CSSSkewY does not support non-angles");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<CSSSkewY>(ay);
}

CSSSkewY::CSSSkewY(CSSNumericValue* ay)
    : CSSTransformComponent(/*is_2d=*/true), ay_(ay) {}

CSSSkewY::~CSSSkewY() = default;

const bindings::WrapperTypeInfo* CSSSkewY::GetWrapperTypeInfo() const {
  return &bindings::V8CSSSkewY::kWrapperTypeInfo;
}

void CSSSkewY::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(ay_);
}

scoped_refptr<const CssValue> CSSSkewY::ToCssValue() const {
  return Function(CssValueId::kSkewY, {Ay()});
}

DOMMatrix* CSSSkewY::ToMatrix(bindings::ExceptionState& exception_state) const {
  const std::optional<double> ay =
      NumberInUnit(*ay_, CssUnit::kDegrees, kNoUnitValue, exception_state);
  return ay ? DOMMatrix::Create()->SkewYSelf(*ay) : nullptr;
}

void CSSSkewY::SetIs2D(bool is_2d) {}

void CSSSkewY::SetAy(CSSNumericValue* ay,
                     bindings::ExceptionState& exception_state) {
  if (!IsAngle(*ay)) {
    exception_state.ThrowTypeError("Must specify an angle unit");
    return;
  }
  ay_ = ay;
}

// static
CSSPerspective* CSSPerspective::Create(
    const CSSPerspectiveValue& length,
    bindings::ExceptionState& exception_state) {
  CSSStyleValue* const value = PerspectiveLength(length, exception_state);
  return value ? bindings::MakeGarbageCollected<CSSPerspective>(value)
               : nullptr;
}

CSSPerspective::CSSPerspective(CSSStyleValue* length)
    : CSSTransformComponent(/*is_2d=*/false), length_(length) {}

CSSPerspective::~CSSPerspective() = default;

const bindings::WrapperTypeInfo* CSSPerspective::GetWrapperTypeInfo() const {
  return &bindings::V8CSSPerspective::kWrapperTypeInfo;
}

void CSSPerspective::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(length_);
}

scoped_refptr<const CssValue> CSSPerspective::ToCssValue() const {
  scoped_refptr<const CssValue> length;
  const CSSUnitValue* const unit_value =
      length_->IsNumericValue()
          ? CSSUnitValue::From(static_cast<const CSSNumericValue&>(*length_))
          : nullptr;
  if (unit_value && unit_value->Value() < 0) {
    // No perspective is negative but that of a calculation.
    const std::shared_ptr<CssMathNode> node = unit_value->ToMathNode();
    node->is_nested_calc = true;
    length = base::MakeRefCounted<CssMathFunctionValue>(
        CssMathFunction(node, CssValueRange::kAll));
  } else {
    length = length_->ToCssValue();
  }
  return length ? base::MakeRefCounted<CssFunctionValue>(
                      CssValueId::kPerspective, CssValueList::Separator::kComma,
                      CssValueList::Values{std::move(length)})
                : nullptr;
}

DOMMatrix* CSSPerspective::ToMatrix(
    bindings::ExceptionState& exception_state) const {
  if (!length_->IsNumericValue()) {
    // None is the identity.
    return DOMMatrix::Create();
  }
  const std::optional<double> length =
      NumberInUnit(static_cast<const CSSNumericValue&>(*length_),
                   CssUnit::kPixels, kNoPixels, exception_state);
  return length ? DOMMatrix::Create()->PerspectiveSelf(std::max(1.0, *length))
                : nullptr;
}

void CSSPerspective::SetIs2D(bool is_2d) {}

v8::Local<v8::Value> CSSPerspective::Length() const {
  return bindings::ToV8(v8::Isolate::GetCurrent(), length_.Get());
}

void CSSPerspective::SetLength(const CSSPerspectiveValue& length,
                               bindings::ExceptionState& exception_state) {
  if (CSSStyleValue* const value = PerspectiveLength(length, exception_state)) {
    length_ = value;
  }
}

// static
CSSMatrixComponent* CSSMatrixComponent::Create(
    DOMMatrixReadOnly* matrix,
    const bindings::CSSMatrixComponentOptions& options) {
  return bindings::MakeGarbageCollected<CSSMatrixComponent>(
      *matrix, options.is_2d.value_or(matrix->Is2D()));
}

// static
CSSMatrixComponent* CSSMatrixComponent::FromCssValue(
    const CssFunctionValue& value) {
  std::vector<double> entries;
  for (size_t i = 0; i < value.size(); ++i) {
    const auto* const argument = DynamicTo<CssPrimitiveValue>(&value.Item(i));
    const std::optional<double> number =
        argument ? argument->GetValueIfKnown() : std::nullopt;
    if (!number) {
      return nullptr;
    }
    entries.push_back(*number);
  }
  const DOMMatrixReadOnly& matrix =
      *DOMMatrixReadOnly::CreateForSerialization(entries);
  return bindings::MakeGarbageCollected<CSSMatrixComponent>(matrix,
                                                            matrix.Is2D());
}

CSSMatrixComponent::CSSMatrixComponent(const DOMMatrixReadOnly& matrix,
                                       bool is_2d)
    : CSSTransformComponent(is_2d), matrix_(DOMMatrix::Create(matrix)) {}

CSSMatrixComponent::~CSSMatrixComponent() = default;

const bindings::WrapperTypeInfo* CSSMatrixComponent::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSMatrixComponent::kWrapperTypeInfo;
}

void CSSMatrixComponent::Trace(cppgc::Visitor* visitor) const {
  CSSTransformComponent::Trace(visitor);
  visitor->Trace(matrix_);
}

scoped_refptr<const CssValue> CSSMatrixComponent::ToCssValue() const {
  const DOMMatrix& m = *matrix_;
  const std::vector<double> entries =
      Is2D() ? std::vector<double>{m.A(), m.B(), m.C(), m.D(), m.E(), m.F()}
             : std::vector<double>{m.M11(), m.M12(), m.M13(), m.M14(),
                                   m.M21(), m.M22(), m.M23(), m.M24(),
                                   m.M31(), m.M32(), m.M33(), m.M34(),
                                   m.M41(), m.M42(), m.M43(), m.M44()};
  CssValueList::Values values;
  for (const double entry : entries) {
    values.push_back(CssNumericLiteralValue::Create(entry, CssUnit::kNumber));
  }
  return base::MakeRefCounted<CssFunctionValue>(
      Is2D() ? CssValueId::kMatrix : CssValueId::kMatrix3d,
      CssValueList::Separator::kComma, std::move(values));
}

DOMMatrix* CSSMatrixComponent::ToMatrix(
    bindings::ExceptionState& exception_state) const {
  if (!Is2D() || matrix_->Is2D()) {
    return DOMMatrix::Create(*matrix_);
  }
  // The part of the matrix in the plane.
  DOMMatrix* const matrix = DOMMatrix::Create();
  matrix->SetA(matrix_->M11());
  matrix->SetB(matrix_->M12());
  matrix->SetC(matrix_->M21());
  matrix->SetD(matrix_->M22());
  matrix->SetE(matrix_->M41());
  matrix->SetF(matrix_->M42());
  return matrix;
}

void CSSMatrixComponent::SetMatrix(DOMMatrix* matrix) {
  matrix_ = matrix;
}

}  // namespace mitto
