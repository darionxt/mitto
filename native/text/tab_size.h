// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/tab_size.h

#ifndef MITTO_TEXT_TAB_SIZE_H_
#define MITTO_TEXT_TAB_SIZE_H_

#include <stdint.h>

namespace mitto::text {

// tab-size, in spaces or in pixels.
enum class TabSizeValueType : uint8_t { kLength, kSpace };

struct TabSize {
  TabSize(float value, TabSizeValueType type = TabSizeValueType::kSpace)
      : value(value), type(type) {}

  bool operator==(const TabSize& other) const = default;

  bool IsSpaces() const { return type == TabSizeValueType::kSpace; }
  float GetPixelSize(float space_width,
                     float letter_spacing,
                     float word_spacing) const {
    return IsSpaces() ? value * (space_width + letter_spacing + word_spacing)
                      : value;
  }

  float value;
  TabSizeValueType type;
};

}  // namespace mitto::text

#endif  // MITTO_TEXT_TAB_SIZE_H_
