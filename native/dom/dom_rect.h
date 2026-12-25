// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Geometry Interfaces' DOMRect: a DOMRectReadOnly whose coordinates and sizes
// a page can set.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_rect.cc

#ifndef MITTO_DOM_DOM_RECT_H_
#define MITTO_DOM_DOM_RECT_H_

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class DOMRect final : public DOMRectReadOnly {
 public:
  static DOMRect* Create(double x, double y, double width, double height);
  // The rect that layout's geometry gives, as CSSOM View hands it out.
  static DOMRect* FromRectF(const gfx::RectF& rect);
  // An empty rectangle at 0, 0, as `new DOMRect()` makes, for a Known Gap that
  // gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  DOMRect(double x, double y, double width, double height);
  ~DOMRect() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  static DOMRect* FromRect(const bindings::DOMRectInit& other);
  void SetX(double x) { x_ = x; }
  void SetY(double y) { y_ = y; }
  void SetWidth(double width) { width_ = width; }
  void SetHeight(double height) { height_ = height; }
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_RECT_H_
