// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Element Timing's PerformanceElementTiming: when the text or an image of an
// element with the attribute `elementtiming` was first painted.
//
// Upstream: third_party/blink/renderer/core/timing/performance_element_timing.h
// Upstream: third_party/blink/renderer/core/timing/performance_element_timing.cc

#ifndef MITTO_DOM_PERFORMANCE_ELEMENT_TIMING_H_
#define MITTO_DOM_PERFORMANCE_ELEMENT_TIMING_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/performance_entry.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class DOMRectReadOnly;
class Element;

class PerformanceElementTiming final : public PerformanceEntry {
 public:
  // What was painted, but for its times. `name` is `text-paint` or
  // `image-paint`, and a text has neither URL nor size.
  struct Content {
    std::u16string name;
    std::u16string url;
    gfx::RectF intersection_rect;
    std::u16string identifier;
    gfx::Size natural_size;
    std::u16string id;
  };

  PerformanceElementTiming(const DOMPaintTimingInfo& paint_timing_info,
                           Content content,
                           double load_time,
                           mitto::Element* element,
                           uint64_t navigation_id);
  ~PerformanceElementTiming() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  double RenderTime() const { return StartTime(); }
  double LoadTime() const { return load_time_; }
  DOMRectReadOnly* IntersectionRect() const { return intersection_rect_.Get(); }
  const std::u16string& Identifier() const { return content_.identifier; }
  uint32_t NaturalWidth() const;
  uint32_t NaturalHeight() const;
  const std::u16string& Id() const { return content_.id; }
  mitto::Element* Element() const;
  const std::u16string& Url() const { return content_.url; }

  // PerformanceEntry:
  Kind GetKind() const override;
  std::u16string_view TypeName() const override;

 protected:
  void BuildJSONValue(V8ObjectBuilder& builder) const override;

 private:
  const Content content_;
  const double load_time_;
  const cppgc::Member<DOMRectReadOnly> intersection_rect_;
  const cppgc::WeakMember<mitto::Element> element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_ELEMENT_TIMING_H_
