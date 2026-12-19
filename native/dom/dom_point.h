// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Geometry Interfaces' DOMPoint: a DOMPointReadOnly that a page may change.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_point.h
// Upstream: third_party/blink/renderer/core/geometry/dom_point.cc

#ifndef MITTO_DOM_DOM_POINT_H_
#define MITTO_DOM_DOM_POINT_H_

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/dom_point_read_only.h"

namespace mitto {

class DOMPoint : public DOMPointReadOnly {
 public:
  static DOMPoint* Create(double x, double y, double z, double w);
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  DOMPoint(double x, double y, double z, double w);
  ~DOMPoint() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. A point of a DOMQuad tells it when x or y
  // change.
  static DOMPoint* FromPoint(const bindings::DOMPointInit& other);
  virtual void SetX(double x) { x_ = x; }
  virtual void SetY(double y) { y_ = y; }
  void SetZ(double z) { z_ = z; }
  void SetW(double w) { w_ = w; }
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_POINT_H_
