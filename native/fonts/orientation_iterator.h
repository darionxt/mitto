// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/orientation_iterator.h

#ifndef MITTO_FONTS_ORIENTATION_ITERATOR_H_
#define MITTO_FONTS_ORIENTATION_ITERATOR_H_

#include <stdint.h>

#include <string_view>

#include "mitto/fonts/font_orientation.h"

namespace mitto::fonts {

// Cuts text in `text-orientation: mixed` into the runs that stand upright and
// those that are turned on their side, by grapheme clusters.
class OrientationIterator {
 public:
  enum RenderOrientation {
    kOrientationKeep,
    kOrientationRotateSideways,
    kOrientationInvalid,

    // When adding values, ensure `kMaxEnumValue` is the largest value to store
    // (values that can be returned for non-empty inputs).
    kMaxEnumValue = kOrientationRotateSideways,
  };

  // `buffer` outlives the iterator. `run_orientation` is kVerticalMixed.
  OrientationIterator(std::u16string_view buffer,
                      FontOrientation run_orientation);
  OrientationIterator(const OrientationIterator&) = delete;
  OrientationIterator& operator=(const OrientationIterator&) = delete;

  // Gives where the next run ends, and how it stands. False at the text's end.
  bool Consume(uint32_t* orientation_limit, RenderOrientation*);

 private:
  const std::u16string_view buffer_;
  uint32_t offset_ = 0;
  bool at_end_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_ORIENTATION_ITERATOR_H_
