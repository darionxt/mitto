// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Geometry Interfaces' DOMQuad: four points, whose bounds it keeps until a
// page moves one of them.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_quad.h
// Upstream: third_party/blink/renderer/core/geometry/dom_quad.cc
// Upstream: third_party/blink/renderer/core/geometry/geometry_util.h

#ifndef MITTO_DOM_DOM_QUAD_H_
#define MITTO_DOM_DOM_QUAD_H_

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/dom_point.h"
#include "ui/gfx/geometry/quad_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

class DOMRect;

class DOMQuad final : public bindings::ScriptWrappable {
 public:
  static DOMQuad* Create(const bindings::DOMPointInit& p1,
                         const bindings::DOMPointInit& p2,
                         const bindings::DOMPointInit& p3,
                         const bindings::DOMPointInit& p4);
  // Of four points in the plane.
  static DOMQuad* FromQuadF(const gfx::QuadF& quad);
  // Four points at 0, 0, 0, 1, as `new DOMQuad()` makes, for a Known Gap that
  // gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  DOMQuad(const bindings::DOMPointInit& p1,
          const bindings::DOMPointInit& p2,
          const bindings::DOMPointInit& p3,
          const bindings::DOMPointInit& p4);
  // The corners of a rectangle, clockwise from x, y.
  DOMQuad(double x, double y, double width, double height);
  ~DOMQuad() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  static DOMQuad* FromRect(const bindings::DOMRectInit& other);
  static DOMQuad* FromQuad(const bindings::DOMQuadInit& other);
  DOMPoint* P1() const { return p1_.Get(); }
  DOMPoint* P2() const { return p2_.Get(); }
  DOMPoint* P3() const { return p3_.Get(); }
  DOMPoint* P4() const { return p4_.Get(); }
  DOMRect* GetBounds();
  v8::Local<v8::Object> ToJSONForBinding() const;

  void set_needs_bounds_calculation(bool value) {
    needs_bounds_calculation_ = value;
  }

 private:
  void CalculateBounds();

  cppgc::Member<DOMPoint> p1_;
  cppgc::Member<DOMPoint> p2_;
  cppgc::Member<DOMPoint> p3_;
  cppgc::Member<DOMPoint> p4_;

  double x_ = 0;
  double y_ = 0;
  double width_ = 0;
  double height_ = 0;
  bool needs_bounds_calculation_ = true;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_QUAD_H_
