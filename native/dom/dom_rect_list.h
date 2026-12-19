// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Geometry Interfaces' DOMRectList: the rects that getClientRects() gives,
// in order, which only exists for compatibility with legacy web content. A
// page makes none itself, as it has no constructor.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_rect_list.h
// Upstream: third_party/blink/renderer/core/geometry/dom_rect_list.cc

#ifndef MITTO_DOM_DOM_RECT_LIST_H_
#define MITTO_DOM_DOM_RECT_LIST_H_

#include <stdint.h>

#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/heap_vector.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DOMRectList final : public bindings::ScriptWrappable {
 public:
  DOMRectList();
  explicit DOMRectList(const std::vector<gfx::RectF>& rects);
  // The bounds of each quad.
  explicit DOMRectList(const std::vector<gfx::QuadF>& quads);
  ~DOMRectList() override;

  // An empty list, for a Known Gap that gives one, such as a range's
  // getClientRects() until ranges have geometry.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: the rect at `index`, or null past the end.
  uint32_t Length() const { return static_cast<uint32_t>(list_.size()); }
  DOMRect* Item(uint32_t index) const;

 private:
  HeapVector<DOMRect> list_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_RECT_LIST_H_
