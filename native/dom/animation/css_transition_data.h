// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The transitions that a style asks for, read from the lists of its transition
// properties.
//
// Upstream: third_party/blink/renderer/core/animation/css/css_transition_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_transition_data.cc

#ifndef MITTO_DOM_ANIMATION_CSS_TRANSITION_DATA_H_
#define MITTO_DOM_ANIMATION_CSS_TRANSITION_DATA_H_

#include <stddef.h>

#include <optional>

#include "mitto/css/css_property.h"
#include "mitto/dom/animation/css_timing_data.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/style/style_animation_data.h"

namespace mitto {

class CssTransitionData : public CssTimingData {
 public:
  // `data` is null for the initial values, `all 0s`.
  explicit CssTransitionData(const StyleAnimationData* data);
  CssTransitionData(const CssTransitionData&);
  CssTransitionData& operator=(const CssTransitionData&);
  ~CssTransitionData();

  // How many properties there are, `none` included.
  size_t Count() const;
  // The one at `index`, which may be `all`, another shorthand or a custom
  // property, or nullopt for `none` and for what names no property.
  std::optional<CssPropertyName> Property(size_t index) const;
  // Whether that one also goes over where no value is between the two.
  bool AllowsDiscrete(size_t index) const;
  Timing ConvertToTiming(size_t index) const;

  // CanStartTransitions(): whether one of them takes any time.
  bool CanStart() const;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_TRANSITION_DATA_H_
