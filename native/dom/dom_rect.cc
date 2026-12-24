// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_rect.h"

#include "mitto/bindings/v8_dom_rect.h"

namespace mitto {

// static
DOMRect* DOMRect::Create(double x, double y, double width, double height) {
  return bindings::MakeGarbageCollected<DOMRect>(x, y, width, height);
}

// static
DOMRect* DOMRect::FromRectF(const gfx::RectF& rect) {
  return Create(rect.x(), rect.y(), rect.width(), rect.height());
}

// static
bindings::ScriptWrappable* DOMRect::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMRect>(
      info, bindings::V8DOMRect::kWrapperTypeInfo, 0.0, 0.0, 0.0, 0.0);
}

DOMRect::DOMRect(double x, double y, double width, double height)
    : DOMRectReadOnly(x, y, width, height) {}

DOMRect::~DOMRect() = default;

const bindings::WrapperTypeInfo* DOMRect::GetWrapperTypeInfo() const {
  return &bindings::V8DOMRect::kWrapperTypeInfo;
}

// static
DOMRect* DOMRect::FromRect(const bindings::DOMRectInit& other) {
  return Create(other.x, other.y, other.width, other.height);
}

}  // namespace mitto
