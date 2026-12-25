// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_matrix.h"

#include <cmath>
#include <limits>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/numerics/angle_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_dom_matrix.h"
#include "mitto/dom/execution_context.h"

namespace mitto {

// static
DOMMatrix* DOMMatrix::Create() {
  return bindings::MakeGarbageCollected<DOMMatrix>(gfx::Transform(), true);
}

// static
DOMMatrix* DOMMatrix::Create(
    const std::optional<bindings::DOMStringOrUnrestrictedDoubleSequence>& init,
    bindings::ExceptionState& exception_state) {
  if (!init) {
    return Create();
  }
  if (const auto* const string = std::get_if<std::u16string>(&*init)) {
    if (!ExecutionContext::Current().IsWindow()) {
      exception_state.ThrowTypeError(
          "DOMMatrix can't be constructed with strings on workers.");
      return nullptr;
    }
    DOMMatrix* const matrix = Create();
    matrix->SetMatrixValueFromString(*string, exception_state);
    return matrix;
  }
  const std::vector<double>& sequence = std::get<std::vector<double>>(*init);
  if (sequence.size() != 6 && sequence.size() != 16) {
    exception_state.ThrowTypeError(
        "The sequence must contain 6 elements for a 2D matrix or 16 elements "
        "for a 3D matrix.");
    return nullptr;
  }
  return CreateForSerialization(sequence);
}

// static
DOMMatrix* DOMMatrix::Create(const DOMMatrixReadOnly& other) {
  return bindings::MakeGarbageCollected<DOMMatrix>(other.Matrix(),
                                                   other.Is2D());
}

// static
bindings::ScriptWrappable* DOMMatrix::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMMatrix>(
      info, bindings::V8DOMMatrix::kWrapperTypeInfo, gfx::Transform(), true);
}

// static
DOMMatrix* DOMMatrix::CreateForSerialization(
    base::span<const double> sequence) {
  return bindings::MakeGarbageCollected<DOMMatrix>(sequence);
}

DOMMatrix::DOMMatrix(const gfx::Transform& matrix, bool is2d)
    : DOMMatrixReadOnly(matrix, is2d) {}

DOMMatrix::DOMMatrix(base::span<const double> sequence)
    : DOMMatrixReadOnly(sequence) {}

DOMMatrix::~DOMMatrix() = default;

const bindings::WrapperTypeInfo* DOMMatrix::GetWrapperTypeInfo() const {
  return &bindings::V8DOMMatrix::kWrapperTypeInfo;
}

// static
DOMMatrix* DOMMatrix::FromMatrix(const bindings::DOMMatrixInit& other,
                                 bindings::ExceptionState& exception_state) {
  bindings::DOMMatrixInit fixed = other;
  if (!ValidateAndFixup(fixed, exception_state)) {
    DCHECK(exception_state.HadException());
    return nullptr;
  }
  return bindings::MakeGarbageCollected<DOMMatrix>(MatrixOf(fixed),
                                                   *fixed.is_2d);
}

// static
DOMMatrix* DOMMatrix::FromFloat32Array(
    v8::Local<v8::Float32Array> array32,
    bindings::ExceptionState& exception_state) {
  const std::optional<std::vector<double>> values =
      ValuesOf(array32, exception_state);
  return values ? CreateForSerialization(*values) : nullptr;
}

// static
DOMMatrix* DOMMatrix::FromFloat64Array(
    v8::Local<v8::Float64Array> array64,
    bindings::ExceptionState& exception_state) {
  const std::optional<std::vector<double>> values =
      ValuesOf(array64, exception_state);
  return values ? CreateForSerialization(*values) : nullptr;
}

void DOMMatrix::SetIs2D(bool value) {
  if (is2d_) {
    is2d_ = value;
  }
}

void DOMMatrix::SetNaN() {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  matrix_ = gfx::Transform::ColMajor(nan, nan, nan, nan, nan, nan, nan, nan,
                                     nan, nan, nan, nan, nan, nan, nan, nan);
}

DOMMatrix* DOMMatrix::MultiplySelf(const bindings::DOMMatrixInit& other,
                                   bindings::ExceptionState& exception_state) {
  const DOMMatrix* const other_matrix = FromMatrix(other, exception_state);
  if (!other_matrix) {
    DCHECK(exception_state.HadException());
    return nullptr;
  }
  return MultiplySelf(*other_matrix);
}

DOMMatrix* DOMMatrix::MultiplySelf(const DOMMatrixReadOnly& other) {
  if (!other.Is2D()) {
    is2d_ = false;
  }
  matrix_ *= other.Matrix();
  return this;
}

DOMMatrix* DOMMatrix::PreMultiplySelf(
    const bindings::DOMMatrixInit& other,
    bindings::ExceptionState& exception_state) {
  const DOMMatrix* const other_matrix = FromMatrix(other, exception_state);
  if (!other_matrix) {
    DCHECK(exception_state.HadException());
    return nullptr;
  }
  if (!other_matrix->Is2D()) {
    is2d_ = false;
  }
  matrix_ = other_matrix->Matrix() * matrix_;
  return this;
}

DOMMatrix* DOMMatrix::TranslateSelf(double tx, double ty, double tz) {
  if (!tx && !ty && !tz) {
    return this;
  }
  if (tz) {
    is2d_ = false;
  }
  if (is2d_) {
    matrix_.Translate(tx, ty);
  } else {
    matrix_.Translate3d(tx, ty, tz);
  }
  return this;
}

// A missing scaleY is scaleX, as Blink's scaleSelf(sx) gives it.
DOMMatrix* DOMMatrix::ScaleSelf(double scale_x,
                                std::optional<double> scale_y,
                                double scale_z,
                                double origin_x,
                                double origin_y,
                                double origin_z) {
  const double sy = scale_y.value_or(scale_x);
  if (scale_z != 1 || origin_z) {
    is2d_ = false;
  }
  if (scale_x == 1 && sy == 1 && scale_z == 1) {
    return this;
  }
  const bool has_translation = origin_x || origin_y || origin_z;
  if (has_translation) {
    TranslateSelf(origin_x, origin_y, origin_z);
  }
  if (is2d_) {
    matrix_.Scale(scale_x, sy);
  } else {
    matrix_.Scale3d(scale_x, sy, scale_z);
  }
  if (has_translation) {
    TranslateSelf(-origin_x, -origin_y, -origin_z);
  }
  return this;
}

DOMMatrix* DOMMatrix::Scale3dSelf(double scale,
                                  double origin_x,
                                  double origin_y,
                                  double origin_z) {
  return ScaleSelf(scale, scale, scale, origin_x, origin_y, origin_z);
}

// With rotX alone, it turns about the z axis, as Blink's rotateSelf(rot_x)
// does; a missing rotY or rotZ is 0.
DOMMatrix* DOMMatrix::RotateSelf(double rot_x,
                                 std::optional<double> rot_y,
                                 std::optional<double> rot_z) {
  double x = rot_x;
  double z = rot_z.value_or(0);
  if (!rot_y && !rot_z) {
    z = rot_x;
    x = 0;
  }
  const double y = rot_y.value_or(0);
  if (z) {
    matrix_.RotateAboutZAxis(z);
  }
  if (y) {
    matrix_.RotateAboutYAxis(y);
    is2d_ = false;
  }
  if (x) {
    matrix_.RotateAboutXAxis(x);
    is2d_ = false;
  }
  return this;
}

DOMMatrix* DOMMatrix::RotateFromVectorSelf(double x, double y) {
  matrix_.Rotate(base::RadToDeg(std::atan2(y, x)));
  return this;
}

DOMMatrix* DOMMatrix::RotateAxisAngleSelf(double x,
                                          double y,
                                          double z,
                                          double angle) {
  matrix_.RotateAbout(x, y, z, angle);
  if (x != 0 || y != 0) {
    is2d_ = false;
  }
  return this;
}

DOMMatrix* DOMMatrix::SkewXSelf(double sx) {
  matrix_.SkewX(sx);
  return this;
}

DOMMatrix* DOMMatrix::SkewYSelf(double sy) {
  matrix_.SkewY(sy);
  return this;
}

DOMMatrix* DOMMatrix::PerspectiveSelf(double depth) {
  matrix_.ApplyPerspectiveDepth(depth);
  return this;
}

DOMMatrix* DOMMatrix::InvertSelf() {
  if (matrix_.GetInverse(&matrix_)) {
    // gfx::Transform::GetInverse() gives a matrix of the plane for one.
    DCHECK(!is2d_ || matrix_.Is2dTransform());
    return this;
  }
  SetNaN();
  SetIs2D(false);
  return this;
}

DOMMatrix* DOMMatrix::SetMatrixValue(
    const std::u16string& transform_list,
    bindings::ExceptionState& exception_state) {
  SetMatrixValueFromString(transform_list, exception_state);
  return this;
}

}  // namespace mitto
