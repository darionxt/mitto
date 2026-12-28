// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/performance_element_timing.cc

#include "mitto/dom/performance_element_timing.h"

#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_performance_element_timing.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/element.h"
#include "mitto/dom/performance.h"

namespace mitto {

PerformanceElementTiming::PerformanceElementTiming(
    const DOMPaintTimingInfo& paint_timing_info,
    Content content,
    double load_time,
    mitto::Element* element,
    uint64_t navigation_id)
    : PerformanceEntry(content.name,
                       paint_timing_info.presentation_time,
                       paint_timing_info.presentation_time,
                       navigation_id),
      content_(std::move(content)),
      load_time_(load_time),
      intersection_rect_(
          DOMRectReadOnly::Create(content_.intersection_rect.x(),
                                  content_.intersection_rect.y(),
                                  content_.intersection_rect.width(),
                                  content_.intersection_rect.height())),
      element_(element) {
  SetPaintTimingInfo(paint_timing_info);
}

PerformanceElementTiming::~PerformanceElementTiming() = default;

const bindings::WrapperTypeInfo* PerformanceElementTiming::GetWrapperTypeInfo()
    const {
  return &bindings::V8PerformanceElementTiming::kWrapperTypeInfo;
}

void PerformanceElementTiming::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(intersection_rect_);
  visitor->Trace(element_);
  PerformanceEntry::Trace(visitor);
}

uint32_t PerformanceElementTiming::NaturalWidth() const {
  return static_cast<uint32_t>(content_.natural_size.width());
}

uint32_t PerformanceElementTiming::NaturalHeight() const {
  return static_cast<uint32_t>(content_.natural_size.height());
}

mitto::Element* PerformanceElementTiming::Element() const {
  mitto::Element* const element = element_.Get();
  return element && Performance::CanExposeNode(*element) ? element : nullptr;
}

PerformanceEntry::Kind PerformanceElementTiming::GetKind() const {
  return kElement;
}

std::u16string_view PerformanceElementTiming::TypeName() const {
  return u"element";
}

void PerformanceElementTiming::BuildJSONValue(V8ObjectBuilder& builder) const {
  PerformanceEntry::BuildJSONValue(builder);
  builder.AddNumber("renderTime", RenderTime());
  builder.AddNumber("loadTime", load_time_);
  builder.Add("intersectionRect",
              intersection_rect_->ToV8(builder.isolate()));
  builder.AddString("identifier", content_.identifier);
  builder.AddNumber("naturalWidth", NaturalWidth());
  builder.AddNumber("naturalHeight", NaturalHeight());
  builder.AddString("id", content_.id);
  builder.AddString("url", content_.url);
}

}  // namespace mitto
