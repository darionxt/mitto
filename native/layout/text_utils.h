// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How wide a text is that is in no box.
//
// Upstream: third_party/blink/renderer/core/layout/text_utils.h
// Upstream: third_party/blink/renderer/core/layout/text_utils.cc

#ifndef MITTO_LAYOUT_TEXT_UTILS_H_
#define MITTO_LAYOUT_TEXT_UTILS_H_

#include <string_view>

namespace mitto {

namespace fonts {
class Font;
}

class ComputedStyle;

// In pixels along the line, for a text that runs from left to right as a whole.
float ComputeTextWidth(std::u16string_view text, const ComputedStyle& style);
float ComputeTextWidth(std::u16string_view text, const fonts::Font& font);

}  // namespace mitto

#endif  // MITTO_LAYOUT_TEXT_UTILS_H_
