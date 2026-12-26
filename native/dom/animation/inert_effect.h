// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// What an effect that no animation has yet will do.
//
// Upstream: third_party/blink/renderer/core/animation/inert_effect.h
// Upstream: third_party/blink/renderer/core/animation/inert_effect.cc

#ifndef MITTO_DOM_ANIMATION_INERT_EFFECT_H_
#define MITTO_DOM_ANIMATION_INERT_EFFECT_H_

#include <optional>
#include <vector>

#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/style/interpolation/interpolation.h"

namespace mitto {

class KeyframeEffectModel;
struct Timing;

struct InertSample {
  // Works it out for an effect with `model` and `timing` whose animation is at
  // `time`, or has none, and goes on at `playback_rate`.
  InertSample(const KeyframeEffectModel& model,
              const Timing& timing,
              std::optional<AnimationTimeDelta> time,
              double playback_rate = 1);
  InertSample();
  InertSample(InertSample&&);
  InertSample& operator=(InertSample&&);
  ~InertSample();

  std::vector<Interpolation> interpolations;
  bool is_current = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_INERT_EFFECT_H_
