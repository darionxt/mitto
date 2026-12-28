// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/largest_contentful_paint.cc

#include "mitto/dom/largest_contentful_paint.h"

#include <utility>

#include "mitto/bindings/v8_largest_contentful_paint.h"
#include "mitto/dom/element.h"
#include "mitto/dom/performance.h"

namespace mitto {

LargestContentfulPaint::LargestContentfulPaint(
    const DOMPaintTimingInfo& paint_timing_info,
    uint64_t size,
    double load_time,
    std::u16string id,
    std::u16string url,
    mitto::Element* element,
    uint64_t navigation_id)
    : PerformanceEntry(std::u16string(),
                       paint_timing_info.presentation_time,
                       paint_timing_info.presentation_time,
                       navigation_id),
      size_(size),
      load_time_(load_time),
      id_(std::move(id)),
      url_(std::move(url)),
      element_(element) {
  SetPaintTimingInfo(paint_timing_info);
}

LargestContentfulPaint::~LargestContentfulPaint() = default;

const bindings::WrapperTypeInfo* LargestContentfulPaint::GetWrapperTypeInfo()
    const {
  return &bindings::V8LargestContentfulPaint::kWrapperTypeInfo;
}

void LargestContentfulPaint::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  PerformanceEntry::Trace(visitor);
}

mitto::Element* LargestContentfulPaint::Element() const {
  mitto::Element* const element = element_.Get();
  return element && Performance::CanExposeNode(*element) ? element : nullptr;
}

PerformanceEntry::Kind LargestContentfulPaint::GetKind() const {
  return kLargestContentfulPaint;
}

std::u16string_view LargestContentfulPaint::TypeName() const {
  return u"largest-contentful-paint";
}

void LargestContentfulPaint::BuildJSONValue(V8ObjectBuilder& builder) const {
  PerformanceEntry::BuildJSONValue(builder);
  builder.AddNumber("size", static_cast<double>(size_));
  builder.AddNumber("renderTime", RenderTime());
  builder.AddNumber("loadTime", load_time_);
  builder.AddString("id", id_);
  builder.AddString("url", url_);
}

}  // namespace mitto
