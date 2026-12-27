// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the lists of an element's animations and those of its transitions have
// in common.
//
// Upstream: third_party/blink/renderer/core/animation/css/css_timing_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_timing_data.cc

#ifndef MITTO_DOM_ANIMATION_CSS_TIMING_DATA_H_
#define MITTO_DOM_ANIMATION_CSS_TIMING_DATA_H_

#include <stddef.h>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/style/style_animation_data.h"
#include "mitto/style/timing_function.h"

namespace mitto {

class CssTimingData {
 public:
  scoped_refptr<const TimingFunction> Easing(size_t index) const;

 protected:
  using Part = StyleAnimationData::Part;

  // `data` is null for the initial values.
  explicit CssTimingData(const StyleAnimationData* data);
  CssTimingData(const CssTimingData&);
  CssTimingData& operator=(const CssTimingData&);
  ~CssTimingData();

  size_t CountOf(Part part) const;
  // The lists that are shorter repeat.
  scoped_refptr<const CssValue> Item(Part part, size_t index) const;
  // Of a part whose items are times.
  AnimationTimeDelta TimeAt(Part part, size_t index) const;

 private:
  scoped_refptr<const StyleAnimationData> data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_TIMING_DATA_H_
