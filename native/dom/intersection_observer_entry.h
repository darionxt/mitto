// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Intersection Observer's IntersectionObserverEntry: an observed element, and
// how much of it showed in the observer's root when that crossed a threshold.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer_entry.h
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer_entry.cc

#ifndef MITTO_DOM_INTERSECTION_OBSERVER_ENTRY_H_
#define MITTO_DOM_INTERSECTION_OBSERVER_ENTRY_H_

#include <optional>

#include "mitto/bindings/script_wrappable.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DOMRectReadOnly;
class Element;
class IntersectionGeometry;

class IntersectionObserverEntry final : public bindings::ScriptWrappable {
 public:
  // `time` is in milliseconds since the time origin of the observer's window.
  // The bounds of the root are there only with `reports_root_bounds`.
  IntersectionObserverEntry(const IntersectionGeometry& geometry,
                            double time,
                            bool reports_root_bounds,
                            Element& target);
  ~IntersectionObserverEntry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. Each read of a rect makes another.
  double Time() const { return time_; }
  DOMRectReadOnly* RootBounds() const;
  DOMRectReadOnly* BoundingClientRect() const;
  DOMRectReadOnly* IntersectionRect() const;
  bool IsIntersecting() const { return is_intersecting_; }
  // Whether nothing covers it, which only an observer with trackVisibility
  // asks. The Runtime cannot tell yet, which is Chrome's answer to an observer
  // that does not ask.
  bool IsVisible() const { return false; }
  double IntersectionRatio() const { return intersection_ratio_; }
  Element* Target() const { return target_.Get(); }

 private:
  const double time_;
  const std::optional<gfx::RectF> root_bounds_;
  const gfx::RectF bounding_client_rect_;
  const gfx::RectF intersection_rect_;
  const double intersection_ratio_;
  const bool is_intersecting_;
  const cppgc::Member<Element> target_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTERSECTION_OBSERVER_ENTRY_H_
