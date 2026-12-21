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
//
// Geometry Interfaces' DOMMatrixReadOnly: a 4x4 matrix, which knows whether
// it was made for the plane. A page may make one of a transform list in CSS,
// whose lengths must be absolute.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_matrix_read_only.h
// Upstream: third_party/blink/renderer/core/geometry/dom_matrix_read_only.cc
// Upstream: third_party/blink/renderer/core/css/resolver/transform_builder.cc
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.h
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/platform/transforms/transform_operations.h
// Upstream: third_party/blink/renderer/platform/transforms/transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/translate_transform_operation.h

#ifndef MITTO_DOM_DOM_MATRIX_READ_ONLY_H_
#define MITTO_DOM_DOM_MATRIX_READ_ONLY_H_

#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "ui/gfx/geometry/transform.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-typed-array.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class DOMMatrix;
class DOMPoint;

class DOMMatrixReadOnly : public bindings::ScriptWrappable {
 public:
  static DOMMatrixReadOnly* Create(
      const std::optional<bindings::DOMStringOrUnrestrictedDoubleSequence>&
          init,
      bindings::ExceptionState& exception_state);
  // The identity, as `new DOMMatrixReadOnly()` makes, for a Known Gap that
  // gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);
  // Of 6 values for the plane or 16 in column-major order, as structured
  // cloning reads them.
  static DOMMatrixReadOnly* CreateForSerialization(
      base::span<const double> sequence);

  DOMMatrixReadOnly(const gfx::Transform& matrix, bool is2d);
  // Of 6 or 16 values, as CreateForSerialization() takes them.
  explicit DOMMatrixReadOnly(base::span<const double> sequence);
  ~DOMMatrixReadOnly() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  static DOMMatrixReadOnly* FromMatrix(
      const bindings::DOMMatrixInit& other,
      bindings::ExceptionState& exception_state);
  static DOMMatrixReadOnly* FromFloat32Array(
      v8::Local<v8::Float32Array> array32,
      bindings::ExceptionState& exception_state);
  static DOMMatrixReadOnly* FromFloat64Array(
      v8::Local<v8::Float64Array> array64,
      bindings::ExceptionState& exception_state);
  double A() const { return M11(); }
  double B() const { return M12(); }
  double C() const { return M21(); }
  double D() const { return M22(); }
  double E() const { return M41(); }
  double F() const { return M42(); }
  double M11() const { return matrix_.rc(0, 0); }
  double M12() const { return matrix_.rc(1, 0); }
  double M13() const { return matrix_.rc(2, 0); }
  double M14() const { return matrix_.rc(3, 0); }
  double M21() const { return matrix_.rc(0, 1); }
  double M22() const { return matrix_.rc(1, 1); }
  double M23() const { return matrix_.rc(2, 1); }
  double M24() const { return matrix_.rc(3, 1); }
  double M31() const { return matrix_.rc(0, 2); }
  double M32() const { return matrix_.rc(1, 2); }
  double M33() const { return matrix_.rc(2, 2); }
  double M34() const { return matrix_.rc(3, 2); }
  double M41() const { return matrix_.rc(0, 3); }
  double M42() const { return matrix_.rc(1, 3); }
  double M43() const { return matrix_.rc(2, 3); }
  double M44() const { return matrix_.rc(3, 3); }
  bool Is2D() const { return is2d_; }
  bool IsIdentity() const { return matrix_.IsIdentity(); }
  DOMMatrix* Translate(double tx, double ty, double tz) const;
  DOMMatrix* Scale(double scale_x,
                   std::optional<double> scale_y,
                   double scale_z,
                   double origin_x,
                   double origin_y,
                   double origin_z) const;
  DOMMatrix* ScaleNonUniform(double scale_x, double scale_y) const;
  DOMMatrix* Scale3d(double scale,
                     double origin_x,
                     double origin_y,
                     double origin_z) const;
  DOMMatrix* Rotate(double rot_x,
                    std::optional<double> rot_y,
                    std::optional<double> rot_z) const;
  DOMMatrix* RotateFromVector(double x, double y) const;
  DOMMatrix* RotateAxisAngle(double x, double y, double z, double angle) const;
  DOMMatrix* SkewX(double sx) const;
  DOMMatrix* SkewY(double sy) const;
  DOMMatrix* Multiply(const bindings::DOMMatrixInit& other,
                      bindings::ExceptionState& exception_state) const;
  DOMMatrix* FlipX() const;
  DOMMatrix* FlipY() const;
  DOMMatrix* Inverse() const;
  DOMPoint* TransformPoint(const bindings::DOMPointInit& point) const;
  v8::Local<v8::Float32Array> ToFloat32Array() const;
  v8::Local<v8::Float64Array> ToFloat64Array() const;
  // The stringifier: matrix() or matrix3d(), which no NaN or infinity has.
  std::u16string ToString(bindings::ExceptionState& exception_state) const;
  v8::Local<v8::Object> ToJSONForBinding() const;

  const gfx::Transform& Matrix() const { return matrix_; }
  // The point x, y, z, w that this transforms, as transformPoint() gives it.
  DOMPoint* Transformed(double x, double y, double z, double w) const;

 protected:
  // The matrix of a transform list of CSS, as DOMMatrix's setMatrixValue()
  // sets it, or a SyntaxError for one that needs an element or a box.
  void SetMatrixValueFromString(const std::u16string& input,
                                bindings::ExceptionState& exception_state);

  // Fills in the members of the plane from their aliases, or false if a pair
  // differs.
  static bool ValidateAndFixup2D(bindings::DOMMatrix2DInit& other);
  // The same, and is2D, or a TypeError.
  static bool ValidateAndFixup(bindings::DOMMatrixInit& other,
                               bindings::ExceptionState& exception_state);
  // The matrix of a dictionary that ValidateAndFixup() filled in.
  static gfx::Transform MatrixOf(const bindings::DOMMatrixInit& other);
  // The 6 or 16 values of fromFloat32Array()'s or fromFloat64Array()'s
  // array, or a TypeError.
  static std::optional<std::vector<double>> ValuesOf(
      v8::Local<v8::Float32Array> array32,
      bindings::ExceptionState& exception_state);
  static std::optional<std::vector<double>> ValuesOf(
      v8::Local<v8::Float64Array> array64,
      bindings::ExceptionState& exception_state);

  gfx::Transform matrix_;
  bool is2d_ = true;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_MATRIX_READ_ONLY_H_
