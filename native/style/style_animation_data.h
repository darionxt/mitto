// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of an element's animations, or of its transitions: for each
// property of them, a list with an item for every animation.
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_timing_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_transition_data.h

#ifndef MITTO_STYLE_STYLE_ANIMATION_DATA_H_
#define MITTO_STYLE_STYLE_ANIMATION_DATA_H_

#include <stddef.h>
#include <stdint.h>

#include <array>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class StyleAnimationData : public base::RefCounted<StyleAnimationData> {
 public:
  enum class Part : uint8_t {
    // Of both.
    kDelayStart,
    kTimingFunction,
    // Of animations.
    kComposition,
    kDirection,
    kDuration,
    kFillMode,
    kIterationCount,
    kName,
    kPlayState,
    kRangeEnd,
    kRangeStart,
    kTimeline,
    kTimelineTriggerActivationRangeEnd,
    kTimelineTriggerActivationRangeStart,
    kTimelineTriggerActiveRangeEnd,
    kTimelineTriggerActiveRangeStart,
    kTimelineTriggerName,
    kTimelineTriggerSource,
    kTriggerAttachments,
    // Of transitions.
    kBehavior,
    kProperty,
    kTransitionDuration,
    kMaxValue = kTransitionDuration,
  };

  StyleAnimationData(const StyleAnimationData&) = delete;
  StyleAnimationData& operator=(const StyleAnimationData&) = delete;

  // `data` with another value for a part, where null is the initial value.
  // `data` itself is null as long as nothing sets a part to another one.
  static scoped_refptr<const StyleAnimationData> With(
      const StyleAnimationData* data,
      Part part,
      scoped_refptr<const CssValue> value);

  // `data` with the part of `parent_data`, which is null like `data`.
  static scoped_refptr<const StyleAnimationData> WithInherited(
      const StyleAnimationData* data,
      Part part,
      const StyleAnimationData* parent_data);

  // The computed value of a part, a list, or null for the initial one. A length
  // in it is in pixels without the zoom.
  static const CssValue* ValueOf(const StyleAnimationData* data, Part part) {
    return data ? data->values_[static_cast<size_t>(part)].get() : nullptr;
  }

  bool operator==(const StyleAnimationData& other) const;

 private:
  friend class base::RefCounted<StyleAnimationData>;

  using Values = std::array<scoped_refptr<const CssValue>,
                            static_cast<size_t>(Part::kMaxValue) + 1>;

  explicit StyleAnimationData(Values values);
  ~StyleAnimationData();

  const Values values_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_ANIMATION_DATA_H_
