// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_quad.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "mitto/bindings/v8_dom_quad.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/performance_entry.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// A point of a quad, which tells the quad that its bounds changed.
class DOMQuadPoint final : public DOMPoint {
 public:
  DOMQuadPoint(double x, double y, double z, double w, DOMQuad* quad)
      : DOMPoint(x, y, z, w), quad_(quad) {}

  static DOMQuadPoint* Create(double x,
                              double y,
                              double z,
                              double w,
                              DOMQuad* quad) {
    return bindings::MakeGarbageCollected<DOMQuadPoint>(x, y, z, w, quad);
  }

  static DOMQuadPoint* FromPoint(const bindings::DOMPointInit& other,
                                 DOMQuad* quad) {
    return Create(other.x, other.y, other.z, other.w, quad);
  }

  void SetX(double x) override {
    DOMPoint::SetX(x);
    if (quad_) {
      quad_->set_needs_bounds_calculation(true);
    }
  }

  void SetY(double y) override {
    DOMPoint::SetY(y);
    if (quad_) {
      quad_->set_needs_bounds_calculation(true);
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(quad_);
    DOMPoint::Trace(visitor);
  }

 private:
  cppgc::WeakMember<DOMQuad> quad_;
};

// Blink's geometry_util NanSafeMin() and NanSafeMax(), which give NaN if
// either does, as Math.min() and Math.max() do.
double NanSafeMin(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  return std::min(a, b);
}

double NanSafeMax(double a, double b) {
  if (std::isnan(a) || std::isnan(b)) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  return std::max(a, b);
}

double NanSafeMin4(double a, double b, double c, double d) {
  return NanSafeMin(NanSafeMin(a, b), NanSafeMin(c, d));
}

double NanSafeMax4(double a, double b, double c, double d) {
  return NanSafeMax(NanSafeMax(a, b), NanSafeMax(c, d));
}

}  // namespace

// static
DOMQuad* DOMQuad::Create(const bindings::DOMPointInit& p1,
                         const bindings::DOMPointInit& p2,
                         const bindings::DOMPointInit& p3,
                         const bindings::DOMPointInit& p4) {
  return bindings::MakeGarbageCollected<DOMQuad>(p1, p2, p3, p4);
}

// static
DOMQuad* DOMQuad::FromQuadF(const gfx::QuadF& quad) {
  bindings::DOMPointInit p1;
  p1.x = quad.p1().x();
  p1.y = quad.p1().y();
  bindings::DOMPointInit p2;
  p2.x = quad.p2().x();
  p2.y = quad.p2().y();
  bindings::DOMPointInit p3;
  p3.x = quad.p3().x();
  p3.y = quad.p3().y();
  bindings::DOMPointInit p4;
  p4.x = quad.p4().x();
  p4.y = quad.p4().y();
  return Create(p1, p2, p3, p4);
}

// static
bindings::ScriptWrappable* DOMQuad::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  const bindings::DOMPointInit origin;
  return bindings::MakeForKnownGap<DOMQuad>(
      info, bindings::V8DOMQuad::kWrapperTypeInfo, origin, origin, origin,
      origin);
}

DOMQuad::DOMQuad(const bindings::DOMPointInit& p1,
                 const bindings::DOMPointInit& p2,
                 const bindings::DOMPointInit& p3,
                 const bindings::DOMPointInit& p4)
    : p1_(DOMQuadPoint::FromPoint(p1, this)),
      p2_(DOMQuadPoint::FromPoint(p2, this)),
      p3_(DOMQuadPoint::FromPoint(p3, this)),
      p4_(DOMQuadPoint::FromPoint(p4, this)) {}

DOMQuad::DOMQuad(double x, double y, double width, double height)
    : p1_(DOMQuadPoint::Create(x, y, 0, 1, this)),
      p2_(DOMQuadPoint::Create(x + width, y, 0, 1, this)),
      p3_(DOMQuadPoint::Create(x + width, y + height, 0, 1, this)),
      p4_(DOMQuadPoint::Create(x, y + height, 0, 1, this)) {}

DOMQuad::~DOMQuad() = default;

const bindings::WrapperTypeInfo* DOMQuad::GetWrapperTypeInfo() const {
  return &bindings::V8DOMQuad::kWrapperTypeInfo;
}

void DOMQuad::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(p1_);
  visitor->Trace(p2_);
  visitor->Trace(p3_);
  visitor->Trace(p4_);
  bindings::ScriptWrappable::Trace(visitor);
}

// static
DOMQuad* DOMQuad::FromRect(const bindings::DOMRectInit& other) {
  return bindings::MakeGarbageCollected<DOMQuad>(other.x, other.y, other.width,
                                                 other.height);
}

// static
DOMQuad* DOMQuad::FromQuad(const bindings::DOMQuadInit& other) {
  const bindings::DOMPointInit origin;
  return Create(other.p_1.value_or(origin), other.p_2.value_or(origin),
                other.p_3.value_or(origin), other.p_4.value_or(origin));
}

DOMRect* DOMQuad::GetBounds() {
  if (needs_bounds_calculation_) {
    CalculateBounds();
  }
  return DOMRect::Create(x_, y_, width_, height_);
}

void DOMQuad::CalculateBounds() {
  x_ = NanSafeMin4(P1()->X(), P2()->X(), P3()->X(), P4()->X());
  y_ = NanSafeMin4(P1()->Y(), P2()->Y(), P3()->Y(), P4()->Y());
  width_ = NanSafeMax4(P1()->X(), P2()->X(), P3()->X(), P4()->X()) - x_;
  height_ = NanSafeMax4(P1()->Y(), P2()->Y(), P3()->Y(), P4()->Y()) - y_;
  needs_bounds_calculation_ = false;
}

// The points themselves, as Blink's V8ObjectBuilder adds them.
v8::Local<v8::Object> DOMQuad::ToJSONForBinding() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  V8ObjectBuilder builder(isolate);
  builder.Add("p1", P1()->ToV8(isolate));
  builder.Add("p2", P2()->ToV8(isolate));
  builder.Add("p3", P3()->ToV8(isolate));
  builder.Add("p4", P4()->ToV8(isolate));
  return builder.Result();
}

}  // namespace mitto
