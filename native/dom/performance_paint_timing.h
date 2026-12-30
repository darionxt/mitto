// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Paint Timing's PerformancePaintTiming: when a document first painted
// anything, and when it first painted text or an image.
//
// Upstream: third_party/blink/renderer/core/timing/performance_paint_timing.h
// Upstream: third_party/blink/renderer/core/timing/performance_paint_timing.cc

#ifndef MITTO_DOM_PERFORMANCE_PAINT_TIMING_H_
#define MITTO_DOM_PERFORMANCE_PAINT_TIMING_H_

#include <stdint.h>

#include <string_view>

#include "mitto/dom/performance_entry.h"

namespace mitto {

class PerformancePaintTiming final : public PerformanceEntry {
 public:
  enum class PaintType { kFirstPaint, kFirstContentfulPaint };

  PerformancePaintTiming(PaintType type,
                         const DOMPaintTimingInfo& paint_timing_info,
                         uint64_t navigation_id);
  ~PerformancePaintTiming() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // PerformanceEntry:
  Kind GetKind() const override;
  std::u16string_view TypeName() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_PAINT_TIMING_H_
