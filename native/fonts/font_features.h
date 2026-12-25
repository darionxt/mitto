// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/font_features.h

#ifndef MITTO_FONTS_FONT_FEATURES_H_
#define MITTO_FONTS_FONT_FEATURES_H_

// clang-format off
#include <hb.h>
// clang-format on

#include <vector>

#include "mitto/fonts/font_description.h"

namespace mitto::fonts {

// The OpenType features that a style turns on and off, beside those that
// HarfBuzz has on by itself: `font-kerning`, `font-variant-ligatures` and the
// spacing between letters, which no ligature may bridge, `-east-asian`,
// `-numeric` and `-position`, and last `font-feature-settings`. Many ask for
// glyphs that the Machine's numbers do not tell, and `font-variant-caps` and
// `-alternates` for none yet (docs/runtime.md).
std::vector<hb_feature_t> GetFontFeatures(const FontDescription& description);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FEATURES_H_
