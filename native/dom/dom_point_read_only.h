// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Geometry Interfaces' DOMPointReadOnly: a point in homogeneous coordinates,
// which a matrix transforms.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_point_read_only.h
// Upstream: third_party/blink/renderer/core/geometry/dom_point_read_only.cc

#ifndef MITTO_DOM_DOM_POINT_READ_ONLY_H_
#define MITTO_DOM_DOM_POINT_READ_ONLY_H_

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class DOMPoint;

class DOMPointReadOnly : public bindings::ScriptWrappable {
 public:
  static DOMPointReadOnly* Create(double x, double y, double z, double w);
  // The point at 0, 0, 0, 1, as `new DOMPointReadOnly()` makes, for a Known
  // Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  DOMPointReadOnly(double x, double y, double z, double w);
  ~DOMPointReadOnly() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  static DOMPointReadOnly* FromPoint(const bindings::DOMPointInit& other);
  double X() const { return x_; }
  double Y() const { return y_; }
  double Z() const { return z_; }
  double W() const { return w_; }
  DOMPoint* MatrixTransform(const bindings::DOMMatrixInit& matrix,
                            bindings::ExceptionState& exception_state) const;
  v8::Local<v8::Object> ToJSONForBinding() const;

 protected:
  double x_;
  double y_;
  double z_;
  double w_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_POINT_READ_ONLY_H_
