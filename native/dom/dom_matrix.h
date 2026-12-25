// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Geometry Interfaces' DOMMatrix: a DOMMatrixReadOnly that a page may change,
// which stays a matrix of the plane only while each change keeps it in the
// plane.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_matrix.h
// Upstream: third_party/blink/renderer/core/geometry/dom_matrix.cc

#ifndef MITTO_DOM_DOM_MATRIX_H_
#define MITTO_DOM_DOM_MATRIX_H_

#include <optional>
#include <string>

#include "base/containers/span.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/dom_matrix_read_only.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-typed-array.h"

namespace mitto {

class DOMMatrix final : public DOMMatrixReadOnly {
 public:
  static DOMMatrix* Create();
  static DOMMatrix* Create(
      const std::optional<bindings::DOMStringOrUnrestrictedDoubleSequence>&
          init,
      bindings::ExceptionState& exception_state);
  // A copy of `other`.
  static DOMMatrix* Create(const DOMMatrixReadOnly& other);
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);
  static DOMMatrix* CreateForSerialization(base::span<const double> sequence);

  DOMMatrix(const gfx::Transform& matrix, bool is2d);
  explicit DOMMatrix(base::span<const double> sequence);
  ~DOMMatrix() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  static DOMMatrix* FromMatrix(const bindings::DOMMatrixInit& other,
                               bindings::ExceptionState& exception_state);
  static DOMMatrix* FromFloat32Array(v8::Local<v8::Float32Array> array32,
                                     bindings::ExceptionState& exception_state);
  static DOMMatrix* FromFloat64Array(v8::Local<v8::Float64Array> array64,
                                     bindings::ExceptionState& exception_state);
  void SetA(double value) { SetM11(value); }
  void SetB(double value) { SetM12(value); }
  void SetC(double value) { SetM21(value); }
  void SetD(double value) { SetM22(value); }
  void SetE(double value) { SetM41(value); }
  void SetF(double value) { SetM42(value); }
  void SetM11(double value) { matrix_.set_rc(0, 0, value); }
  void SetM12(double value) { matrix_.set_rc(1, 0, value); }
  void SetM13(double value) {
    matrix_.set_rc(2, 0, value);
    SetIs2D(!value);
  }
  void SetM14(double value) {
    matrix_.set_rc(3, 0, value);
    SetIs2D(!value);
  }
  void SetM21(double value) { matrix_.set_rc(0, 1, value); }
  void SetM22(double value) { matrix_.set_rc(1, 1, value); }
  void SetM23(double value) {
    matrix_.set_rc(2, 1, value);
    SetIs2D(!value);
  }
  void SetM24(double value) {
    matrix_.set_rc(3, 1, value);
    SetIs2D(!value);
  }
  void SetM31(double value) {
    matrix_.set_rc(0, 2, value);
    SetIs2D(!value);
  }
  void SetM32(double value) {
    matrix_.set_rc(1, 2, value);
    SetIs2D(!value);
  }
  void SetM33(double value) {
    matrix_.set_rc(2, 2, value);
    SetIs2D(value == 1);
  }
  void SetM34(double value) {
    matrix_.set_rc(3, 2, value);
    SetIs2D(!value);
  }
  void SetM41(double value) { matrix_.set_rc(0, 3, value); }
  void SetM42(double value) { matrix_.set_rc(1, 3, value); }
  void SetM43(double value) {
    matrix_.set_rc(2, 3, value);
    SetIs2D(!value);
  }
  void SetM44(double value) {
    matrix_.set_rc(3, 3, value);
    SetIs2D(value == 1);
  }
  DOMMatrix* MultiplySelf(const bindings::DOMMatrixInit& other,
                          bindings::ExceptionState& exception_state);
  DOMMatrix* PreMultiplySelf(const bindings::DOMMatrixInit& other,
                             bindings::ExceptionState& exception_state);
  DOMMatrix* TranslateSelf(double tx, double ty, double tz);
  DOMMatrix* ScaleSelf(double scale_x,
                       std::optional<double> scale_y,
                       double scale_z,
                       double origin_x,
                       double origin_y,
                       double origin_z);
  DOMMatrix* Scale3dSelf(double scale,
                         double origin_x,
                         double origin_y,
                         double origin_z);
  DOMMatrix* RotateSelf(double rot_x,
                        std::optional<double> rot_y,
                        std::optional<double> rot_z);
  DOMMatrix* RotateFromVectorSelf(double x, double y);
  DOMMatrix* RotateAxisAngleSelf(double x, double y, double z, double angle);
  DOMMatrix* SkewXSelf(double sx);
  DOMMatrix* SkewYSelf(double sy);
  DOMMatrix* InvertSelf();
  DOMMatrix* SetMatrixValue(const std::u16string& transform_list,
                            bindings::ExceptionState& exception_state);

  // Of a perspective of `depth`, for the CSS Typed OM. It leaves is2D as it is.
  DOMMatrix* PerspectiveSelf(double depth);
  // Multiplies this by `other` on the right.
  DOMMatrix* MultiplySelf(const DOMMatrixReadOnly& other);

 private:
  // Keeps is2D only for a true `value`: a matrix that left the plane does
  // not come back to it.
  void SetIs2D(bool value);
  void SetNaN();
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_MATRIX_H_
