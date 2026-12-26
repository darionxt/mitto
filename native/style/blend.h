// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What is `progress` of the way from one number to another, which may be before
// 0 or after 1.
//
// Upstream: third_party/blink/renderer/platform/geometry/blend.h

#ifndef MITTO_STYLE_BLEND_H_
#define MITTO_STYLE_BLEND_H_

namespace mitto {

inline double Blend(double from, double to, double progress) {
  return from + (to - from) * progress;
}

inline float Blend(float from, float to, double progress) {
  return static_cast<float>(from + (to - from) * progress);
}

}  // namespace mitto

#endif  // MITTO_STYLE_BLEND_H_
