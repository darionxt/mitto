// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// https://drafts.csswg.org/css-fonts-4/#font-display-desc
//
// Upstream: third_party/blink/renderer/core/css/font_display.h

#ifndef MITTO_CSS_FONT_DISPLAY_H_
#define MITTO_CSS_FONT_DISPLAY_H_

#include <stdint.h>

namespace mitto {

class CssValue;

enum class FontDisplay : uint8_t { kAuto, kBlock, kSwap, kFallback, kOptional };

// What the descriptor's value says, where null is for none.
FontDisplay FontDisplayFromCssValue(const CssValue* value);

}  // namespace mitto

#endif  // MITTO_CSS_FONT_DISPLAY_H_
