// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The keyframes of an effect, and what they set at a time of an iteration.
//
// Upstream: third_party/blink/renderer/core/animation/interpolation_effect.h
// Upstream: third_party/blink/renderer/core/animation/interpolation_effect.cc
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect_model.h
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect_model.cc

#ifndef MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_MODEL_H_
#define MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_MODEL_H_

#include <memory>
#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/timing_function.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

using KeyframeVector = std::vector<std::unique_ptr<Keyframe>>;

class KeyframeEffectModel final {
 public:
  // `default_easing` is that of a property up to its first keyframe, where none
  // is at the start: that of the last keyframe at 0 if there is one.
  explicit KeyframeEffectModel(
      KeyframeVector keyframes,
      CompositeOperation composite = CompositeOperation::kReplace,
      scoped_refptr<const TimingFunction> default_easing =
          LinearTimingFunction::Shared());
  // CssKeyframeEffectModel: one with the keyframes of an @keyframes rule, whose
  // animation has `default_easing`. A clone of it is no such model.
  static std::unique_ptr<KeyframeEffectModel> CreateForCss(
      KeyframeVector keyframes,
      CompositeOperation composite,
      scoped_refptr<const TimingFunction> default_easing);
  KeyframeEffectModel(const KeyframeEffectModel&) = delete;
  KeyframeEffectModel& operator=(const KeyframeEffectModel&) = delete;
  ~KeyframeEffectModel();

  const KeyframeVector& Frames() const { return keyframes_; }
  bool HasFrames() const { return !keyframes_.empty(); }
  void SetFrames(KeyframeVector keyframes);

  CompositeOperation Composite() const { return composite_; }
  void SetComposite(CompositeOperation composite);

  bool IsCss() const { return is_css_; }
  const scoped_refptr<const TimingFunction>& DefaultEasing() const {
    return default_easing_;
  }

  // Whether a keyframe has such a property.
  bool HasLogicalProperty() const;
  // Keyframe::SetLogicalPropertyResolutionContext() of every keyframe. Returns
  // whether that changed one.
  bool SetLogicalPropertyResolutionContext(
      WritingDirectionMode writing_direction);

  // The properties of every keyframe that can be reached, each once.
  std::vector<CssPropertyName> Properties() const;
  // DynamicProperties(): those of them that do not have one value all along.
  std::vector<CssPropertyName> ChangingProperties() const;

  // What the keyframes do to each of the properties at `progress`, which may
  // be before 0 or after 1. `limit_direction` says which value an easing has
  // where it jumps.
  std::vector<Interpolation> Sample(
      double progress,
      TimingFunction::LimitDirection limit_direction) const;

  std::unique_ptr<KeyframeEffectModel> Clone() const;

  // Where each of `keyframes`, whose offsets do not decrease, is in an
  // iteration, with those of no offset evenly spaced between the others. It is
  // NaN for one at an offset of a timeline's range.
  // https://drafts.csswg.org/web-animations-1/#compute-missing-keyframe-offsets
  static std::vector<double> GetComputedOffsets(
      const KeyframeVector& keyframes);

 private:
  // A part of the iteration in which one property goes from the value of a
  // keyframe to that of the next: Blink's InterpolationRecord.
  struct Interval;
  // What the keyframes set one property to.
  struct PropertyKeyframe;

  void ResolveComputedOffsets();
  const std::vector<Interval>& EnsureIntervals() const;
  static void AddIntervals(const CssPropertyName& property,
                           std::vector<PropertyKeyframe> keyframes,
                           const TimingFunction& easing_at_start,
                           std::vector<Interval>& intervals);

  KeyframeVector keyframes_;
  CompositeOperation composite_;
  // Never null.
  const scoped_refptr<const TimingFunction> default_easing_;
  bool is_css_ = false;
  // Nullopt until EnsureIntervals() works them out.
  mutable std::optional<std::vector<Interval>> intervals_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_MODEL_H_
