// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/intersection_observer_entry.h"

#include "mitto/bindings/v8_intersection_observer_entry.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/intersection_geometry.h"

namespace mitto {

namespace {

// DOMRectReadOnly::FromRectF().
DOMRectReadOnly* ToDOMRect(const gfx::RectF& rect) {
  return DOMRectReadOnly::Create(rect.x(), rect.y(), rect.width(),
                                 rect.height());
}

}  // namespace

IntersectionObserverEntry::IntersectionObserverEntry(
    const IntersectionGeometry& geometry,
    double time,
    bool reports_root_bounds,
    Element& target)
    : time_(time),
      root_bounds_(reports_root_bounds ? std::optional(geometry.RootRect())
                                       : std::nullopt),
      bounding_client_rect_(geometry.TargetRect()),
      intersection_rect_(geometry.IntersectionRect()),
      intersection_ratio_(geometry.IntersectionRatio()),
      is_intersecting_(geometry.IsIntersecting()),
      target_(&target) {
  ReportIfKnownGapOfRects(target, "IntersectionObserver.prototype.observe");
}

IntersectionObserverEntry::~IntersectionObserverEntry() = default;

const bindings::WrapperTypeInfo* IntersectionObserverEntry::GetWrapperTypeInfo()
    const {
  return &bindings::V8IntersectionObserverEntry::kWrapperTypeInfo;
}

void IntersectionObserverEntry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(target_);
  bindings::ScriptWrappable::Trace(visitor);
}

DOMRectReadOnly* IntersectionObserverEntry::RootBounds() const {
  return root_bounds_ ? ToDOMRect(*root_bounds_) : nullptr;
}

DOMRectReadOnly* IntersectionObserverEntry::BoundingClientRect() const {
  return ToDOMRect(bounding_client_rect_);
}

DOMRectReadOnly* IntersectionObserverEntry::IntersectionRect() const {
  return ToDOMRect(intersection_rect_);
}

}  // namespace mitto
