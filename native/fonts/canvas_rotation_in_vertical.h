// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/canvas_rotation_in_vertical.h

#ifndef MITTO_FONTS_CANVAS_ROTATION_IN_VERTICAL_H_
#define MITTO_FONTS_CANVAS_ROTATION_IN_VERTICAL_H_

namespace mitto::fonts {

// How a run of vertical text is drawn: upright, from top to bottom, or turned
// on its side as horizontal text is, and at a made-up slant or not.
enum class CanvasRotationInVertical : char {
  kRegular = 0,
  kRotateCanvasUpright = 1,
  kOblique = 2,
  kRotateCanvasUprightOblique = 3,
};

inline constexpr bool IsCanvasRotationInVerticalUpright(
    CanvasRotationInVertical r) {
  return static_cast<char>(r) &
         static_cast<char>(CanvasRotationInVertical::kRotateCanvasUpright);
}

inline constexpr bool IsCanvasRotationOblque(CanvasRotationInVertical r) {
  return static_cast<char>(r) &
         static_cast<char>(CanvasRotationInVertical::kOblique);
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_CANVAS_ROTATION_IN_VERTICAL_H_
