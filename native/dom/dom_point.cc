// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_point.h"

#include "mitto/bindings/v8_dom_point.h"

namespace mitto {

// static
DOMPoint* DOMPoint::Create(double x, double y, double z, double w) {
  return bindings::MakeGarbageCollected<DOMPoint>(x, y, z, w);
}

// static
bindings::ScriptWrappable* DOMPoint::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMPoint>(
      info, bindings::V8DOMPoint::kWrapperTypeInfo, 0.0, 0.0, 0.0, 1.0);
}

DOMPoint::DOMPoint(double x, double y, double z, double w)
    : DOMPointReadOnly(x, y, z, w) {}

DOMPoint::~DOMPoint() = default;

const bindings::WrapperTypeInfo* DOMPoint::GetWrapperTypeInfo() const {
  return &bindings::V8DOMPoint::kWrapperTypeInfo;
}

// static
DOMPoint* DOMPoint::FromPoint(const bindings::DOMPointInit& other) {
  return Create(other.x, other.y, other.z, other.w);
}

void DOMPoint::SetX(double x) {
  x_ = x;
}

void DOMPoint::SetY(double y) {
  y_ = y;
}

}  // namespace mitto
