// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/color_scheme_flags.h

#ifndef MITTO_STYLE_COLOR_SCHEME_FLAGS_H_
#define MITTO_STYLE_COLOR_SCHEME_FLAGS_H_

#include <stdint.h>

#include "mitto/style/computed_style_constants.h"

namespace mitto {

// The color schemes that an element or a page says it supports. `normal` is
// none of them.
enum class ColorSchemeFlags : uint8_t {
  kNormal = 0,
  kDark = 1 << 0,
  kLight = 1 << 1,
  kOnly = 1 << 2,
};
template <>
inline constexpr bool kIsStyleFlags<ColorSchemeFlags> = true;

}  // namespace mitto

#endif  // MITTO_STYLE_COLOR_SCHEME_FLAGS_H_
