// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The interface LargestContentfulPaint: the largest text or image that a
// document had painted by then.
//
// Upstream: third_party/blink/renderer/core/timing/largest_contentful_paint.h
// Upstream: third_party/blink/renderer/core/timing/largest_contentful_paint.cc

#ifndef MITTO_DOM_LARGEST_CONTENTFUL_PAINT_H_
#define MITTO_DOM_LARGEST_CONTENTFUL_PAINT_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/performance_entry.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;

class LargestContentfulPaint final : public PerformanceEntry {
 public:
  // `element` is null for the content of a pseudo-element.
  LargestContentfulPaint(const DOMPaintTimingInfo& paint_timing_info,
                         uint64_t size,
                         double load_time,
                         std::u16string id,
                         std::u16string url,
                         mitto::Element* element,
                         uint64_t navigation_id);
  ~LargestContentfulPaint() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  double RenderTime() const { return StartTime(); }
  double LoadTime() const { return load_time_; }
  uint64_t Size() const { return size_; }
  const std::u16string& Id() const { return id_; }
  const std::u16string& Url() const { return url_; }
  // Null once a script must not see it.
  mitto::Element* Element() const;

  // PerformanceEntry:
  Kind GetKind() const override;
  std::u16string_view TypeName() const override;

 protected:
  void BuildJSONValue(V8ObjectBuilder& builder) const override;

 private:
  const uint64_t size_;
  const double load_time_;
  const std::u16string id_;
  const std::u16string url_;
  const cppgc::WeakMember<mitto::Element> element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LARGEST_CONTENTFUL_PAINT_H_
