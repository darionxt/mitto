// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/dom_matrix_read_only.h"

#include <stdint.h>
#include <string.h>

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_dom_matrix_read_only.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/dom/dom_matrix.h"
#include "mitto/dom/dom_point.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/transform_operations.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

constexpr char kWrongLength[] =
    "The sequence must contain 6 elements for a 2D matrix or 16 elements for "
    "a 3D matrix.";
// What DOMMatrixReadOnly.fromFloat32Array() alone says, as Blink's does.
constexpr char kWrongLengthOfReadOnlyFloat32Array[] =
    "The sequence must contain 6 elements for a 2D matrix or 16 elements a "
    "for 3D matrix.";

// SetDictionaryMembers(): a member of the plane that is missing takes its
// alias's value, or the identity's.
void SetDictionaryMembers(bindings::DOMMatrix2DInit& other) {
  if (!other.m_11) {
    other.m_11 = other.a.value_or(1);
  }
  if (!other.m_12) {
    other.m_12 = other.b.value_or(0);
  }
  if (!other.m_21) {
    other.m_21 = other.c.value_or(0);
  }
  if (!other.m_22) {
    other.m_22 = other.d.value_or(1);
  }
  if (!other.m_41) {
    other.m_41 = other.e.value_or(0);
  }
  if (!other.m_42) {
    other.m_42 = other.f.value_or(0);
  }
}

// Whether a member and its alias, where both are there, differ, which two
// NaNs do not.
bool Differ(const std::optional<double>& alias,
            const std::optional<double>& member) {
  return alias && member && *alias != *member &&
         !(std::isnan(*alias) && std::isnan(*member));
}

// Whether a dictionary that ValidateAndFixup() filled in has a value off the
// plane's.
bool IsOffThePlane(const bindings::DOMMatrixInit& other) {
  return other.m_31 || other.m_32 || other.m_13 || other.m_23 || other.m_43 ||
         other.m_14 || other.m_24 || other.m_34 || other.m_33 != 1 ||
         other.m_44 != 1;
}

// CSSPrimitiveValue::IsRelativeUnit(): a percentage, or a length relative to
// a font, the viewport or a container.
bool IsRelativeUnit(CssUnit unit) {
  return unit == CssUnit::kPercentage || IsRelativeLengthUnit(unit);
}

// CSSMathExpressionNode::MayHaveRelativeUnit(): whether a literal anywhere in
// the expression has a relative unit.
bool MayHaveRelativeUnit(const CssMathNode& node) {
  if (node.kind == CssMathNode::Kind::kLiteral && IsRelativeUnit(node.unit)) {
    return true;
  }
  for (const auto& operand : node.operands) {
    if (MayHaveRelativeUnit(*operand)) {
      return true;
    }
  }
  return false;
}

// TransformBuilder::IsResolvableAtParseTime(): whether every value of every
// function of the list needs neither an element nor a relative unit.
bool IsResolvableAtParseTime(const CssValueList& list) {
  for (const scoped_refptr<const CssValue>& function : list) {
    for (const scoped_refptr<const CssValue>& item :
         To<CssFunctionValue>(*function)) {
      if (const auto* const math =
              DynamicTo<CssMathFunctionValue>(item.get())) {
        if (MayHaveRelativeUnit(math->function().root()) ||
            math->IsElementDependent()) {
          return false;
        }
      } else if (const auto* const literal =
                     DynamicTo<CssNumericLiteralValue>(item.get());
                 literal && IsRelativeUnit(literal->unit())) {
        // Not an identifier, as perspective(none) has, which needs neither.
        return false;
      }
    }
  }
  return true;
}

// TransformOperation::Is3DOperation(): by the function alone, even where its
// values keep to the plane.
bool Is3DOperation(const TransformOperation& operation) {
  switch (operation.function) {
    case CssValueId::kScaleZ:
    case CssValueId::kScale3d:
    case CssValueId::kTranslateZ:
    case CssValueId::kTranslate3d:
    case CssValueId::kRotateX:
    case CssValueId::kRotateY:
    case CssValueId::kRotate3d:
    case CssValueId::kMatrix3d:
    case CssValueId::kPerspective:
      return true;
    default:
      return false;
  }
}

// TransformOperations::BoxSizeDependencies(): whether a translation is a
// percentage of the box.
bool DependsOnBoxSize(const TransformOperations& operations) {
  for (const TransformOperation& operation : operations) {
    if (const auto* const translate =
            std::get_if<TransformOperation::Translate>(&operation.parts)) {
      if (translate->x.HasPercent() || translate->y.HasPercent()) {
        return true;
      }
    }
  }
  return false;
}

// StrictCSSParserContext(): the standard mode, secure as the context is.
scoped_refptr<const CssParserContext> StrictParserContext() {
  CssParserContext::Options options;
  options.features =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
  options.is_secure_context = ExecutionContext::Current().IsSecureContext();
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

// The 6 or 16 values of a typed array, or a TypeError.
template <typename Element, typename Array>
std::optional<std::vector<double>> TypedArrayValues(
    v8::Local<Array> array,
    bindings::ExceptionState& exception_state) {
  const size_t length = array->Length();
  if (length != 6 && length != 16) {
    exception_state.ThrowTypeError(kWrongLength);
    return std::nullopt;
  }
  std::array<Element, 16> elements{};
  array->CopyContents(elements.data(), length * sizeof(Element));
  return std::vector<double>(elements.begin(), elements.begin() + length);
}

// The matrix's values in column-major order, as a typed array of `Array` of
// the receiver's realm, whose ScriptState Blink's bindings wrap it with.
template <typename Array, typename Element>
v8::Local<Array> NewArray(const std::array<Element, 16>& values) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope realm_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  const v8::Local<v8::ArrayBuffer> buffer =
      v8::ArrayBuffer::New(isolate, sizeof(values));
  // SAFETY: the new buffer holds sizeof(values) bytes, which the values fill.
  UNSAFE_BUFFERS(memcpy(buffer->Data(), values.data(), sizeof(values)));
  return Array::New(buffer, 0, values.size());
}

}  // namespace

// static
DOMMatrixReadOnly* DOMMatrixReadOnly::Create(
    const std::optional<bindings::DOMStringOrUnrestrictedDoubleSequence>& init,
    bindings::ExceptionState& exception_state) {
  if (!init) {
    return bindings::MakeGarbageCollected<DOMMatrixReadOnly>(gfx::Transform(),
                                                             true);
  }
  if (const auto* const string = std::get_if<std::u16string>(&*init)) {
    if (!ExecutionContext::Current().IsWindow()) {
      exception_state.ThrowTypeError(
          "DOMMatrix can't be constructed with strings on workers.");
      return nullptr;
    }
    DOMMatrixReadOnly* const matrix =
        bindings::MakeGarbageCollected<DOMMatrixReadOnly>(gfx::Transform(),
                                                          true);
    matrix->SetMatrixValueFromString(*string, exception_state);
    return matrix;
  }
  const std::vector<double>& sequence = std::get<std::vector<double>>(*init);
  if (sequence.size() != 6 && sequence.size() != 16) {
    exception_state.ThrowTypeError(kWrongLength);
    return nullptr;
  }
  return bindings::MakeGarbageCollected<DOMMatrixReadOnly>(
      base::span(sequence));
}

// static
bindings::ScriptWrappable* DOMMatrixReadOnly::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMMatrixReadOnly>(
      info, bindings::V8DOMMatrixReadOnly::kWrapperTypeInfo, gfx::Transform(),
      true);
}

// static
DOMMatrixReadOnly* DOMMatrixReadOnly::CreateForSerialization(
    base::span<const double> sequence) {
  return bindings::MakeGarbageCollected<DOMMatrixReadOnly>(sequence);
}

DOMMatrixReadOnly::DOMMatrixReadOnly(const gfx::Transform& matrix, bool is2d)
    : matrix_(matrix), is2d_(is2d) {}

DOMMatrixReadOnly::DOMMatrixReadOnly(base::span<const double> sequence) {
  if (sequence.size() == 6) {
    matrix_ = gfx::Transform::Affine(sequence[0], sequence[1], sequence[2],
                                     sequence[3], sequence[4], sequence[5]);
    is2d_ = true;
  } else if (sequence.size() == 16) {
    matrix_ = gfx::Transform::ColMajor(
        sequence[0], sequence[1], sequence[2], sequence[3], sequence[4],
        sequence[5], sequence[6], sequence[7], sequence[8], sequence[9],
        sequence[10], sequence[11], sequence[12], sequence[13], sequence[14],
        sequence[15]);
    is2d_ = false;
  } else {
    NOTREACHED();
  }
}

DOMMatrixReadOnly::~DOMMatrixReadOnly() = default;

const bindings::WrapperTypeInfo* DOMMatrixReadOnly::GetWrapperTypeInfo() const {
  return &bindings::V8DOMMatrixReadOnly::kWrapperTypeInfo;
}

// static
bool DOMMatrixReadOnly::ValidateAndFixup2D(bindings::DOMMatrix2DInit& other) {
  if (Differ(other.a, other.m_11) || Differ(other.b, other.m_12) ||
      Differ(other.c, other.m_21) || Differ(other.d, other.m_22) ||
      Differ(other.e, other.m_41) || Differ(other.f, other.m_42)) {
    return false;
  }
  SetDictionaryMembers(other);
  return true;
}

// static
bool DOMMatrixReadOnly::ValidateAndFixup(
    bindings::DOMMatrixInit& other,
    bindings::ExceptionState& exception_state) {
  if (!ValidateAndFixup2D(other)) {
    exception_state.ThrowTypeError(
        "Property mismatch on matrix initialization.");
    return false;
  }
  if (other.is_2d.value_or(false) && IsOffThePlane(other)) {
    exception_state.ThrowTypeError(
        "The is2D member is set to true but the input matrix is a 3d matrix.");
    return false;
  }
  if (!other.is_2d) {
    other.is_2d = !IsOffThePlane(other);
  }
  return true;
}

// static
gfx::Transform DOMMatrixReadOnly::MatrixOf(
    const bindings::DOMMatrixInit& other) {
  if (*other.is_2d) {
    return gfx::Transform::Affine(*other.m_11, *other.m_12, *other.m_21,
                                  *other.m_22, *other.m_41, *other.m_42);
  }
  return gfx::Transform::ColMajor(
      *other.m_11, *other.m_12, other.m_13, other.m_14, *other.m_21,
      *other.m_22, other.m_23, other.m_24, other.m_31, other.m_32, other.m_33,
      other.m_34, *other.m_41, *other.m_42, other.m_43, other.m_44);
}

// static
DOMMatrixReadOnly* DOMMatrixReadOnly::FromMatrix(
    const bindings::DOMMatrixInit& other,
    bindings::ExceptionState& exception_state) {
  bindings::DOMMatrixInit fixed = other;
  if (!ValidateAndFixup(fixed, exception_state)) {
    DCHECK(exception_state.HadException());
    return nullptr;
  }
  return bindings::MakeGarbageCollected<DOMMatrixReadOnly>(MatrixOf(fixed),
                                                           *fixed.is_2d);
}

// static
DOMMatrixReadOnly* DOMMatrixReadOnly::FromFloat32Array(
    v8::Local<v8::Float32Array> array32,
    bindings::ExceptionState& exception_state) {
  if (array32->Length() != 6 && array32->Length() != 16) {
    exception_state.ThrowTypeError(kWrongLengthOfReadOnlyFloat32Array);
    return nullptr;
  }
  const std::optional<std::vector<double>> values =
      ValuesOf(array32, exception_state);
  return values ? CreateForSerialization(*values) : nullptr;
}

// static
DOMMatrixReadOnly* DOMMatrixReadOnly::FromFloat64Array(
    v8::Local<v8::Float64Array> array64,
    bindings::ExceptionState& exception_state) {
  const std::optional<std::vector<double>> values =
      ValuesOf(array64, exception_state);
  return values ? CreateForSerialization(*values) : nullptr;
}

// static
std::optional<std::vector<double>> DOMMatrixReadOnly::ValuesOf(
    v8::Local<v8::Float32Array> array32,
    bindings::ExceptionState& exception_state) {
  return TypedArrayValues<float>(array32, exception_state);
}

// static
std::optional<std::vector<double>> DOMMatrixReadOnly::ValuesOf(
    v8::Local<v8::Float64Array> array64,
    bindings::ExceptionState& exception_state) {
  return TypedArrayValues<double>(array64, exception_state);
}

DOMMatrix* DOMMatrixReadOnly::Translate(double tx, double ty, double tz) const {
  return DOMMatrix::Create(*this)->TranslateSelf(tx, ty, tz);
}

DOMMatrix* DOMMatrixReadOnly::Scale(double scale_x,
                                    std::optional<double> scale_y,
                                    double scale_z,
                                    double origin_x,
                                    double origin_y,
                                    double origin_z) const {
  return DOMMatrix::Create(*this)->ScaleSelf(scale_x, scale_y, scale_z,
                                             origin_x, origin_y, origin_z);
}

DOMMatrix* DOMMatrixReadOnly::ScaleNonUniform(double scale_x,
                                              double scale_y) const {
  return DOMMatrix::Create(*this)->ScaleSelf(scale_x, scale_y, 1, 0, 0, 0);
}

DOMMatrix* DOMMatrixReadOnly::Scale3d(double scale,
                                      double origin_x,
                                      double origin_y,
                                      double origin_z) const {
  return DOMMatrix::Create(*this)->Scale3dSelf(scale, origin_x, origin_y,
                                               origin_z);
}

DOMMatrix* DOMMatrixReadOnly::Rotate(double rot_x,
                                     std::optional<double> rot_y,
                                     std::optional<double> rot_z) const {
  return DOMMatrix::Create(*this)->RotateSelf(rot_x, rot_y, rot_z);
}

DOMMatrix* DOMMatrixReadOnly::RotateFromVector(double x, double y) const {
  return DOMMatrix::Create(*this)->RotateFromVectorSelf(x, y);
}

DOMMatrix* DOMMatrixReadOnly::RotateAxisAngle(double x,
                                              double y,
                                              double z,
                                              double angle) const {
  return DOMMatrix::Create(*this)->RotateAxisAngleSelf(x, y, z, angle);
}

DOMMatrix* DOMMatrixReadOnly::SkewX(double sx) const {
  return DOMMatrix::Create(*this)->SkewXSelf(sx);
}

DOMMatrix* DOMMatrixReadOnly::SkewY(double sy) const {
  return DOMMatrix::Create(*this)->SkewYSelf(sy);
}

DOMMatrix* DOMMatrixReadOnly::Multiply(
    const bindings::DOMMatrixInit& other,
    bindings::ExceptionState& exception_state) const {
  return DOMMatrix::Create(*this)->MultiplySelf(other, exception_state);
}

DOMMatrix* DOMMatrixReadOnly::FlipX() const {
  DOMMatrix* const flip_x = DOMMatrix::Create(*this);
  flip_x->SetM11(-M11());
  flip_x->SetM12(-M12());
  flip_x->SetM13(-M13());
  flip_x->SetM14(-M14());
  return flip_x;
}

DOMMatrix* DOMMatrixReadOnly::FlipY() const {
  DOMMatrix* const flip_y = DOMMatrix::Create(*this);
  flip_y->SetM21(-M21());
  flip_y->SetM22(-M22());
  flip_y->SetM23(-M23());
  flip_y->SetM24(-M24());
  return flip_y;
}

DOMMatrix* DOMMatrixReadOnly::Inverse() const {
  return DOMMatrix::Create(*this)->InvertSelf();
}

DOMPoint* DOMMatrixReadOnly::TransformPoint(
    const bindings::DOMPointInit& point) const {
  return Transformed(point.x, point.y, point.z, point.w);
}

DOMPoint* DOMMatrixReadOnly::Transformed(double x,
                                         double y,
                                         double z,
                                         double w) const {
  if (Is2D() && z == 0 && w == 1) {
    return DOMPoint::Create(x * M11() + y * M21() + M41(),
                            x * M12() + y * M22() + M42(), 0, 1);
  }
  return DOMPoint::Create(x * M11() + y * M21() + z * M31() + w * M41(),
                          x * M12() + y * M22() + z * M32() + w * M42(),
                          x * M13() + y * M23() + z * M33() + w * M43(),
                          x * M14() + y * M24() + z * M34() + w * M44());
}

v8::Local<v8::Float32Array> DOMMatrixReadOnly::ToFloat32Array() const {
  std::array<float, 16> values;
  matrix_.GetColMajorF(values);
  return NewArray<v8::Float32Array>(values);
}

v8::Local<v8::Float64Array> DOMMatrixReadOnly::ToFloat64Array() const {
  std::array<double, 16> values;
  matrix_.GetColMajor(values);
  return NewArray<v8::Float64Array>(values);
}

std::u16string DOMMatrixReadOnly::ToString(
    bindings::ExceptionState& exception_state) const {
  const std::array<double, 6> plane = {A(), B(), C(), D(), E(), F()};
  const std::array<double, 16> space = {
      M11(), M12(), M13(), M14(), M21(), M22(), M23(), M24(),
      M31(), M32(), M33(), M34(), M41(), M42(), M43(), M44()};
  const base::span<const double> values = Is2D()
                                              ? base::span<const double>(plane)
                                              : base::span<const double>(space);
  for (const double value : values) {
    if (!std::isfinite(value)) {
      exception_state.ThrowDOMException(
          "InvalidStateError",
          "DOMMatrix cannot be serialized with NaN or Infinity values.");
      return std::u16string();
    }
  }
  std::u16string result = Is2D() ? u"matrix(" : u"matrix3d(";
  for (size_t i = 0; i < values.size(); ++i) {
    if (i) {
      result += u", ";
    }
    result += SerializeForNumberType(values[i]);
  }
  result += u")";
  return result;
}

v8::Local<v8::Object> DOMMatrixReadOnly::ToJSONForBinding() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  V8ObjectBuilder builder(isolate);
  builder.AddNumber("a", A());
  builder.AddNumber("b", B());
  builder.AddNumber("c", C());
  builder.AddNumber("d", D());
  builder.AddNumber("e", E());
  builder.AddNumber("f", F());
  builder.AddNumber("m11", M11());
  builder.AddNumber("m12", M12());
  builder.AddNumber("m13", M13());
  builder.AddNumber("m14", M14());
  builder.AddNumber("m21", M21());
  builder.AddNumber("m22", M22());
  builder.AddNumber("m23", M23());
  builder.AddNumber("m24", M24());
  builder.AddNumber("m31", M31());
  builder.AddNumber("m32", M32());
  builder.AddNumber("m33", M33());
  builder.AddNumber("m34", M34());
  builder.AddNumber("m41", M41());
  builder.AddNumber("m42", M42());
  builder.AddNumber("m43", M43());
  builder.AddNumber("m44", M44());
  builder.Add("is2D", v8::Boolean::New(isolate, Is2D()));
  builder.Add("isIdentity", v8::Boolean::New(isolate, IsIdentity()));
  return builder.Result();
}

void DOMMatrixReadOnly::SetMatrixValueFromString(
    const std::u16string& input,
    bindings::ExceptionState& exception_state) {
  const std::u16string_view string =
      input.empty() ? std::u16string_view(u"matrix(1, 0, 0, 1, 0, 0)")
                    : std::u16string_view(input);
  const scoped_refptr<const CssParserContext> context = StrictParserContext();
  // CSSParser::ParseSingleValue(), which tries the fast path first.
  const scoped_refptr<const CssValue> value =
      ParseCssSingleValue(CssPropertyId::kTransform, string, *context);
  if (!value || value->IsCssWideKeyword()) {
    std::string message = "Failed to parse '";
    message += base::UTF16ToUTF8(input);
    message += "'.";
    exception_state.ThrowDOMException("SyntaxError", message);
    return;
  }

  if (const auto* const identifier =
          DynamicTo<CssIdentifierValue>(value.get())) {
    DCHECK_EQ(identifier->value_id(), CssValueId::kNone);
    matrix_.MakeIdentity();
    is2d_ = true;
    return;
  }

  if (!IsResolvableAtParseTime(To<CssValueList>(*value))) {
    exception_state.ThrowDOMException(
        "SyntaxError", "Values must be resolvable at parse time");
    return;
  }

  // CSSToLengthConversionData(/*element=*/nullptr): no unit that needs one
  // gets here.
  CssToLengthConversionData::Flags flags = 0;
  const CssToLengthConversionData::FontSizes font_sizes{FontSizeStyle(),
                                                        FontSizeStyle()};
  const CssToLengthConversionData conversion_data(
      WritingMode::kHorizontalTb, font_sizes, font_sizes,
      CssToLengthConversionData::ViewportSize(), 1, flags,
      /*element=*/nullptr);
  const TransformOperations operations =
      CreateTransformOperations(*value, conversion_data);
  if (DependsOnBoxSize(operations)) {
    exception_state.ThrowDOMException(
        "SyntaxError", "Lengths must be absolute, not depend on the box size");
    return;
  }

  matrix_ = TransformOf(operations, gfx::SizeF(0, 0));
  is2d_ = true;
  for (const TransformOperation& operation : operations) {
    if (Is3DOperation(operation)) {
      is2d_ = false;
    }
  }
}

}  // namespace mitto
