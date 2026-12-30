// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/performance_paint_timing.cc

#include "mitto/dom/performance_paint_timing.h"

#include "mitto/bindings/v8_performance_paint_timing.h"

namespace mitto {

PerformancePaintTiming::PerformancePaintTiming(
    PaintType type,
    const DOMPaintTimingInfo& paint_timing_info,
    uint64_t navigation_id)
    : PerformanceEntry(type == PaintType::kFirstPaint
                           ? u"first-paint"
                           : u"first-contentful-paint",
                       paint_timing_info.presentation_time,
                       paint_timing_info.presentation_time,
                       navigation_id) {
  SetPaintTimingInfo(paint_timing_info);
}

PerformancePaintTiming::~PerformancePaintTiming() = default;

const bindings::WrapperTypeInfo* PerformancePaintTiming::GetWrapperTypeInfo()
    const {
  return &bindings::V8PerformancePaintTiming::kWrapperTypeInfo;
}

PerformanceEntry::Kind PerformancePaintTiming::GetKind() const {
  return kPaint;
}

std::u16string_view PerformancePaintTiming::TypeName() const {
  return u"paint";
}

}  // namespace mitto
