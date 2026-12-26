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
// The keyframes of an effect, and what they set at a time of an iteration.
//
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect_model.h
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect_model.cc

#ifndef MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_MODEL_H_
#define MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_MODEL_H_

#include <memory>
#include <vector>

#include "mitto/css/css_property.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/dom/animation/keyframe.h"

namespace mitto {

using KeyframeVector = std::vector<std::unique_ptr<Keyframe>>;

class KeyframeEffectModel final {
 public:
  explicit KeyframeEffectModel(
      KeyframeVector keyframes,
      CompositeOperation composite = CompositeOperation::kReplace);
  KeyframeEffectModel(const KeyframeEffectModel&) = delete;
  KeyframeEffectModel& operator=(const KeyframeEffectModel&) = delete;
  ~KeyframeEffectModel();

  const KeyframeVector& Frames() const { return keyframes_; }
  bool HasFrames() const { return !keyframes_.empty(); }
  void SetFrames(KeyframeVector keyframes);

  CompositeOperation Composite() const { return composite_; }
  void SetComposite(CompositeOperation composite) { composite_ = composite; }

  // The properties of every keyframe that can be reached, each once.
  std::vector<CssPropertyName> Properties() const;

  std::unique_ptr<KeyframeEffectModel> Clone() const;

  // Where each of `keyframes`, whose offsets do not decrease, is in an
  // iteration, with those of no offset evenly spaced between the others. It is
  // NaN for one at an offset of a timeline's range.
  // https://drafts.csswg.org/web-animations-1/#compute-missing-keyframe-offsets
  static std::vector<double> GetComputedOffsets(
      const KeyframeVector& keyframes);

 private:
  void ResolveComputedOffsets();

  KeyframeVector keyframes_;
  CompositeOperation composite_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_MODEL_H_
