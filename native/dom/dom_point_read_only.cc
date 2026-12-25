// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_point_read_only.h"

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_dom_point_read_only.h"
#include "mitto/dom/dom_matrix_read_only.h"
#include "mitto/dom/dom_point.h"
#include "mitto/dom/performance_entry.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// static
DOMPointReadOnly* DOMPointReadOnly::Create(double x,
                                           double y,
                                           double z,
                                           double w) {
  return bindings::MakeGarbageCollected<DOMPointReadOnly>(x, y, z, w);
}

// static
bindings::ScriptWrappable* DOMPointReadOnly::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMPointReadOnly>(
      info, bindings::V8DOMPointReadOnly::kWrapperTypeInfo, 0.0, 0.0, 0.0, 1.0);
}

DOMPointReadOnly::DOMPointReadOnly(double x, double y, double z, double w)
    : x_(x), y_(y), z_(z), w_(w) {}

DOMPointReadOnly::~DOMPointReadOnly() = default;

const bindings::WrapperTypeInfo* DOMPointReadOnly::GetWrapperTypeInfo() const {
  return &bindings::V8DOMPointReadOnly::kWrapperTypeInfo;
}

// static
DOMPointReadOnly* DOMPointReadOnly::FromPoint(
    const bindings::DOMPointInit& other) {
  return Create(other.x, other.y, other.z, other.w);
}

DOMPoint* DOMPointReadOnly::MatrixTransform(
    const bindings::DOMMatrixInit& matrix,
    bindings::ExceptionState& exception_state) const {
  const DOMMatrixReadOnly* const transform =
      DOMMatrixReadOnly::FromMatrix(matrix, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return transform->Transformed(x_, y_, z_, w_);
}

v8::Local<v8::Object> DOMPointReadOnly::ToJSONForBinding() const {
  V8ObjectBuilder builder(v8::Isolate::GetCurrent());
  builder.AddNumber("x", X());
  builder.AddNumber("y", Y());
  builder.AddNumber("z", Z());
  builder.AddNumber("w", W());
  return builder.Result();
}

}  // namespace mitto
